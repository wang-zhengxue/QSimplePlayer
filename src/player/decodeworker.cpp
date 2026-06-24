#include "decodeworker.h"

#include "ffmpegutils.h"
#include "packetqueue.h"
#include "playbacksession.h"
#include "playercore.h"
#include "../video/videoframeprovider.h"

#include <QImage>
#include <QMetaObject>
#include <QThread>

#include <algorithm>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace
{
constexpr AVSampleFormat kTargetAudioSampleFormat = AV_SAMPLE_FMT_S16;
}

DecodeWorker::DecodeWorker(PlayerCore *playerCore,
                           PlaybackSession *session,
                           VideoFrameProvider *videoFrameProvider,
                           StreamType streamType)
    : QObject(nullptr)
    , m_playerCore(playerCore)
    , m_session(session)
    , m_videoFrameProvider(videoFrameProvider)
    , m_streamType(streamType)
{
}

void DecodeWorker::run()
{
    if (!m_playerCore || !m_session || !codecContext() || !stream() || !packetQueue()) {
        m_reachedEnd = false;
        return;
    }

    m_decodeFrame = av_frame_alloc();
    if (!m_decodeFrame) {
        m_reachedEnd = false;
        return;
    }

    bool reachedEnd = false;
    bool failed = false;
    m_observedSeekSerial = m_session->seekSerial.load();
    resetPlaybackClock();

    while (!m_session->stopRequested.load()) {
        if (m_session->pauseRequested.load()) {
            QThread::msleep(30);
            continue;
        }

        AVPacket *packet = nullptr;
        const PacketQueue::PopResult popResult = packetQueue()->pop(&packet);
        if (popResult == PacketQueue::PopResult::Finished) {
            reachedEnd = drainDecoder();
            break;
        }
        if (popResult == PacketQueue::PopResult::Flush) {
            avcodec_flush_buffers(codecContext());
            m_observedSeekSerial = m_session->seekSerial.load();
#ifdef Q_OS_WIN
            if (isAudio()) {
                cleanupAudioBuffers(true);
                if (m_session->swrContext) {
                    swr_close(m_session->swrContext);
                    const int reinitResult = swr_init(m_session->swrContext);
                    if (reinitResult < 0) {
                        qWarning().noquote() << "FFmpeg audio resampler reset failed:" << ffmpegErrorString(reinitResult);
                    }
                }
            }
#endif
            m_session->audioClockMs = -1;
            resetPlaybackClock();
            continue;
        }

        const int sendResult = avcodec_send_packet(codecContext(), packet);
        av_packet_free(&packet);
        if (sendResult < 0) {
            qWarning().noquote() << "FFmpeg send packet failed:" << ffmpegErrorString(sendResult);
            continue;
        }

        if (!receiveDecodedFrames(false)) {
            failed = true;
            break;
        }
    }

#ifdef Q_OS_WIN
    if (isAudio()) {
        cleanupAudioBuffers(true);
    }
#endif
    if (m_decodeFrame) {
        av_frame_free(&m_decodeFrame);
    }
    m_reachedEnd = reachedEnd && !failed && !m_session->stopRequested.load();
}

bool DecodeWorker::reachedEnd() const
{
    return m_reachedEnd;
}

bool DecodeWorker::isAudio() const
{
    return m_streamType == StreamType::Audio;
}

AVCodecContext *DecodeWorker::codecContext() const
{
    return isAudio() ? m_session->audioCodecContext : m_session->videoCodecContext;
}

AVStream *DecodeWorker::stream() const
{
    const int streamIndex = isAudio() ? m_session->audioStreamIndex : m_session->videoStreamIndex;
    if (streamIndex < 0 || !m_session->formatContext) {
        return nullptr;
    }
    return m_session->formatContext->streams[streamIndex];
}

PacketQueue *DecodeWorker::packetQueue() const
{
    return isAudio() ? m_session->audioPacketQueue : m_session->videoPacketQueue;
}

bool DecodeWorker::receiveDecodedFrames(bool draining, bool *decoderExhausted)
{
    while (!m_session->stopRequested.load()) {
        const int receiveResult = avcodec_receive_frame(codecContext(), m_decodeFrame);
        if (receiveResult == AVERROR(EAGAIN)) {
            if (decoderExhausted) {
                *decoderExhausted = false;
            }
            return true;
        }
        if (receiveResult == AVERROR_EOF) {
            if (decoderExhausted) {
                *decoderExhausted = true;
            }
            return true;
        }
        if (receiveResult < 0) {
            qWarning().noquote() << "FFmpeg receive frame failed:" << ffmpegErrorString(receiveResult);
            return false;
        }

        const bool handled = handleDecodedFrame(m_decodeFrame);
        av_frame_unref(m_decodeFrame);
        if (!handled) {
            return draining || m_session->seekRequested.load() || m_session->seekSerial.load() != m_observedSeekSerial;
        }
    }

    return false;
}

bool DecodeWorker::drainDecoder()
{
    const int sendResult = avcodec_send_packet(codecContext(), nullptr);
    if (sendResult < 0 && sendResult != AVERROR_EOF) {
        qWarning().noquote() << "FFmpeg drain decoder failed:" << ffmpegErrorString(sendResult);
        return false;
    }

    bool decoderExhausted = false;
    while (!m_session->stopRequested.load()) {
        if (!receiveDecodedFrames(true, &decoderExhausted)) {
            return false;
        }
        if (decoderExhausted) {
            return true;
        }
    }

    return false;
}

bool DecodeWorker::handleDecodedFrame(AVFrame *frame)
{
    double ptsSeconds = streamPtsSeconds(frame, stream());

    if (!isAudio()) {
        const double frameDurationSeconds = streamFrameDurationSeconds(frame, stream());
        if (ptsSeconds < 0.0 || ptsSeconds + 0.0005 < m_nextVideoPtsSeconds) {
            ptsSeconds = m_nextVideoPtsSeconds;
        }

        const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
        if (!waitForVideoPresentation(ptsSeconds)) {
            return false;
        }

        if (m_session->audioStreamIndex < 0) {
            QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), ptsMs]() {
                if (playerCore) {
                    playerCore->updatePlaybackPosition(ptsMs);
                }
            }, Qt::QueuedConnection);
        }

        presentVideoFrame(frame);
        m_nextVideoPtsSeconds = ptsSeconds + frameDurationSeconds;
        return true;
    }

    const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
    return playAudioFrame(frame, ptsMs);
}

void DecodeWorker::resetPlaybackClock()
{
    m_playbackClock.invalidate();
    m_playbackClockBasePtsSeconds = -1.0;
    m_accumulatedPausedMs = 0;
    m_pauseStartedElapsedMs = 0;
    m_pauseAccountingActive = false;
    m_nextVideoPtsSeconds = 0.0;
}

qint64 DecodeWorker::playbackElapsedMs()
{
    if (!m_playbackClock.isValid()) {
        return 0;
    }

    qint64 elapsedMs = m_playbackClock.elapsed() - m_accumulatedPausedMs;
    if (m_pauseAccountingActive) {
        elapsedMs -= (m_playbackClock.elapsed() - m_pauseStartedElapsedMs);
    }
    return std::max<qint64>(0, elapsedMs);
}

void DecodeWorker::updatePauseAccounting()
{
    if (!m_playbackClock.isValid()) {
        return;
    }

    if (m_session->pauseRequested.load()) {
        if (!m_pauseAccountingActive) {
            m_pauseStartedElapsedMs = m_playbackClock.elapsed();
            m_pauseAccountingActive = true;
        }
        return;
    }

    if (m_pauseAccountingActive) {
        m_accumulatedPausedMs += m_playbackClock.elapsed() - m_pauseStartedElapsedMs;
        m_pauseAccountingActive = false;
    }
}

bool DecodeWorker::waitForVideoPresentation(double ptsSeconds)
{
    if (isAudio() || !m_session || ptsSeconds < 0.0) {
        return true;
    }

    const float speed = m_playerCore->playbackSpeed();
    if (speed <= 0.0f) {
        return true;
    }

    if (!m_playbackClock.isValid()) {
        m_playbackClock.start();
        m_playbackClockBasePtsSeconds = std::max(0.0, ptsSeconds);
        m_accumulatedPausedMs = 0;
        m_pauseStartedElapsedMs = 0;
        m_pauseAccountingActive = false;
        return true;
    }

    if (m_playbackClockBasePtsSeconds < 0.0) {
        m_playbackClockBasePtsSeconds = std::max(0.0, ptsSeconds);
    }

    const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
    const double relativePtsSeconds = std::max(0.0, ptsSeconds - m_playbackClockBasePtsSeconds);
    const qint64 targetPresentationMs = static_cast<qint64>(relativePtsSeconds * 1000.0 / speed);

    while (!m_session->stopRequested.load()) {
        if (m_session->seekRequested.load() || m_session->seekSerial.load() != m_observedSeekSerial) {
            return false;
        }

        updatePauseAccounting();

        if (m_session->audioStreamIndex >= 0) {
            const qint64 audioClockMs = m_session->audioClockMs.load();
            if (audioClockMs >= 0) {
                const qint64 remainingAudioLeadMs = ptsMs - audioClockMs;
                if (remainingAudioLeadMs <= 5) {
                    return true;
                }
                QThread::msleep(static_cast<unsigned long>(std::min<qint64>(remainingAudioLeadMs, 10)));
                continue;
            }
        }

        const qint64 remainingMs = targetPresentationMs - playbackElapsedMs();
        if (remainingMs <= 0) {
            return true;
        }

        QThread::msleep(static_cast<unsigned long>(std::min<qint64>(remainingMs, 10)));
    }

    return false;
}

void DecodeWorker::presentVideoFrame(const AVFrame *frame)
{
    if (!m_session || !m_session->swsContext || !m_videoFrameProvider || !frame || !m_session->videoCodecContext) {
        return;
    }

    sws_scale(
        m_session->swsContext,
        frame->data,
        frame->linesize,
        0,
        m_session->videoCodecContext->height,
        m_session->rgbFrame->data,
        m_session->rgbFrame->linesize);

    QImage image(
        reinterpret_cast<const uchar *>(m_session->rgbFrame->data[0]),
        m_session->videoCodecContext->width,
        m_session->videoCodecContext->height,
        m_session->rgbFrame->linesize[0],
        QImage::Format_RGB888);

    m_videoFrameProvider->updateFrame(image.copy());
    QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore)]() {
        if (playerCore) {
            playerCore->notifyVideoFrameUpdated();
        }
    }, Qt::QueuedConnection);
}

#ifdef Q_OS_WIN
int DecodeWorker::queuedAudioMs() const
{
    int queuedSamples = 0;
    for (const PendingAudioBuffer &buffer : m_pendingAudioBuffers) {
        queuedSamples += buffer.sampleCount;
    }
    return queuedSamples * 1000 / kTargetAudioSampleRate;
}

void DecodeWorker::cleanupAudioBuffers(bool force)
{
    if (!m_session || !m_session->waveOut) {
        m_pendingAudioBuffers.clear();
        return;
    }

    if (force && !m_pendingAudioBuffers.empty()) {
        waveOutReset(m_session->waveOut);
    }

    for (auto it = m_pendingAudioBuffers.begin(); it != m_pendingAudioBuffers.end();) {
        if (!force && (it->header.dwFlags & WHDR_DONE) == 0) {
            ++it;
            continue;
        }

        if (it->prepared) {
            waveOutUnprepareHeader(m_session->waveOut, &it->header, sizeof(it->header));
        }
        it = m_pendingAudioBuffers.erase(it);
    }
}
#endif

bool DecodeWorker::playAudioFrame(AVFrame *frame, qint64 ptsMs)
{
    if (!m_session || !m_session->swrContext || !frame) {
        return true;
    }

    const int outputSamples = av_rescale_rnd(
        swr_get_delay(m_session->swrContext, frame->sample_rate) + frame->nb_samples,
        kTargetAudioSampleRate,
        frame->sample_rate,
        AV_ROUND_UP);

    const int outputBytes = av_samples_get_buffer_size(
        nullptr,
        m_session->targetAudioChannels,
        outputSamples,
        kTargetAudioSampleFormat,
        1);
    if (outputBytes <= 0) {
        return false;
    }

    m_audioBuffer.resize(outputBytes);
    uint8_t *outputData[1] = {
        reinterpret_cast<uint8_t *>(m_audioBuffer.data())
    };

    const int convertedSamples = swr_convert(
        m_session->swrContext,
        outputData,
        outputSamples,
        const_cast<const uint8_t **>(frame->extended_data),
        frame->nb_samples);
    if (convertedSamples < 0) {
        qWarning().noquote() << "FFmpeg audio resample failed:" << ffmpegErrorString(convertedSamples);
        return false;
    }

    const int convertedBytes = av_samples_get_buffer_size(
        nullptr,
        m_session->targetAudioChannels,
        convertedSamples,
        kTargetAudioSampleFormat,
        1);
    if (convertedBytes <= 0) {
        return false;
    }

    const qint64 frameDurationMs = static_cast<qint64>(std::max(1, convertedSamples * 1000 / kTargetAudioSampleRate));

    if (m_playerCore->muted() || m_playerCore->volume() <= 0.0f) {
        if (ptsMs >= 0) {
            const qint64 audiblePositionMs = std::max<qint64>(0, ptsMs);
            m_session->audioClockMs = audiblePositionMs;
            QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), audiblePositionMs]() {
                if (playerCore) {
                    playerCore->updatePlaybackPosition(audiblePositionMs);
                }
            }, Qt::QueuedConnection);
        }
        QThread::msleep(static_cast<unsigned long>(frameDurationMs));
        return true;
    }

    auto *samples = reinterpret_cast<int16_t *>(m_audioBuffer.data());
    const int sampleCount = convertedBytes / static_cast<int>(sizeof(int16_t));
    const float volume = m_playerCore->volume();
    for (int i = 0; i < sampleCount; ++i) {
        const int scaled = static_cast<int>(std::lround(samples[i] * volume));
        samples[i] = static_cast<int16_t>(std::clamp(scaled, -32768, 32767));
    }

#ifdef Q_OS_WIN
    if (!m_session->waveOut) {
        return false;
    }

    cleanupAudioBuffers(false);
    while (!m_session->stopRequested.load() && !m_session->seekRequested.load() && m_session->seekSerial.load() == m_observedSeekSerial && queuedAudioMs() > kMaxQueuedAudioMs) {
        cleanupAudioBuffers(false);
        QThread::msleep(5);
    }

    if (m_session->stopRequested.load() || m_session->seekRequested.load() || m_session->seekSerial.load() != m_observedSeekSerial) {
        cleanupAudioBuffers(false);
        return true;
    }

    m_pendingAudioBuffers.emplace_back();
    PendingAudioBuffer &pendingBuffer = m_pendingAudioBuffers.back();
    pendingBuffer.data = m_audioBuffer.left(convertedBytes);
    pendingBuffer.sampleCount = convertedSamples;
    pendingBuffer.header.lpData = pendingBuffer.data.data();
    pendingBuffer.header.dwBufferLength = static_cast<DWORD>(pendingBuffer.data.size());
    // 将内存缓冲区注册到音频设备驱动，使其可以被播放
    MMRESULT prepareResult = waveOutPrepareHeader(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
    if (prepareResult != MMSYSERR_NOERROR) {
        m_pendingAudioBuffers.pop_back();
        return false;
    }
    pendingBuffer.prepared = true;
    // 将音频缓冲区提交到播放队列，实际触发音频数据的播放
    MMRESULT writeResult = waveOutWrite(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
    if (writeResult != MMSYSERR_NOERROR) {
        waveOutUnprepareHeader(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
        m_pendingAudioBuffers.pop_back();
        return false;
    }
    cleanupAudioBuffers(false);
    const int queuedAfterWriteMs = queuedAudioMs();
    if (ptsMs >= 0) {
        const qint64 audiblePositionMs = std::max<qint64>(0, ptsMs + frameDurationMs - queuedAfterWriteMs);
        m_session->audioClockMs = audiblePositionMs;
        QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), audiblePositionMs]() {
            if (playerCore) {
                playerCore->updatePlaybackPosition(audiblePositionMs);
            }
        }, Qt::QueuedConnection);
    }
#else
    if (ptsMs >= 0) {
        const qint64 audiblePositionMs = std::max<qint64>(0, ptsMs);
        m_session->audioClockMs = audiblePositionMs;
        QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), audiblePositionMs]() {
            if (playerCore) {
                playerCore->updatePlaybackPosition(audiblePositionMs);
            }
        }, Qt::QueuedConnection);
    }
    QThread::msleep(static_cast<unsigned long>(frameDurationMs));
#endif

    return true;
}