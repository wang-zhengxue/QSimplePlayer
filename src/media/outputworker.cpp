#include "outputworker.h"

#include "../platform/audiooutput.h"
#include "../platform/audioresampler.h"
#include "ffmpegutils.h"
#include "framequeue.h"
#include "playbacksession.h"
#include "../player/playercore.h"
#include "../platform/videoscaler.h"
#include "../platform/videoframeprovider.h"

#include <QImage>
#include <QMetaObject>
#include <QThread>

#include <algorithm>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/samplefmt.h>
}

namespace
{
constexpr AVSampleFormat kTargetAudioSampleFormat = AV_SAMPLE_FMT_S16;
}

OutputWorker::OutputWorker(PlayerCore *playerCore,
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

void OutputWorker::run()
{
    if (!m_playerCore || !m_session || !stream() || !frameQueue()) {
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

        AVFrame *frame = nullptr;
        const FrameQueue::PopResult popResult = frameQueue()->pop(&frame);
        if (popResult == FrameQueue::PopResult::Finished) {
            reachedEnd = true;
            break;
        }
        if (popResult == FrameQueue::PopResult::Flush) {
            m_observedSeekSerial = m_session->seekSerial.load();
            if (isAudio()) {
                if (m_session->audioOutput) {
                    m_session->audioOutput->reset();
                }
                if (m_session->audioResampler) {
                    QString resetError;
                    if (!m_session->audioResampler->reset(&resetError)) {
                        qWarning().noquote() << resetError;
                    }
                }
            }
            m_session->audioClockMs = -1;
            resetPlaybackClock();
            continue;
        }

        const bool handled = handleFrame(frame);
        av_frame_free(&frame);
        if (!handled) {
            failed = !m_session->stopRequested.load()
                && !m_session->seekRequested.load()
                && m_session->seekSerial.load() == m_observedSeekSerial;
            if (failed) {
                break;
            }
        }
    }

    if (isAudio() && m_session->audioOutput) {
        m_session->audioOutput->reset();
    }
    m_reachedEnd = reachedEnd && !failed && !m_session->stopRequested.load();
}

bool OutputWorker::reachedEnd() const
{
    return m_reachedEnd;
}

bool OutputWorker::isAudio() const
{
    return m_streamType == StreamType::Audio;
}

FrameQueue *OutputWorker::frameQueue() const
{
    return isAudio() ? m_session->audioFrameQueue : m_session->videoFrameQueue;
}

AVStream *OutputWorker::stream() const
{
    const int streamIndex = isAudio() ? m_session->audioStreamIndex : m_session->videoStreamIndex;
    if (streamIndex < 0 || !m_session->formatContext) {
        return nullptr;
    }
    return m_session->formatContext->streams[streamIndex];
}

bool OutputWorker::handleFrame(AVFrame *frame)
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

void OutputWorker::resetPlaybackClock()
{
    m_playbackClock.invalidate();
    m_playbackClockBasePtsSeconds = -1.0;
    m_accumulatedPausedMs = 0;
    m_pauseStartedElapsedMs = 0;
    m_pauseAccountingActive = false;
    m_nextVideoPtsSeconds = 0.0;
}

qint64 OutputWorker::playbackElapsedMs()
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

void OutputWorker::updatePauseAccounting()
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

bool OutputWorker::waitForVideoPresentation(double ptsSeconds)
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

void OutputWorker::presentVideoFrame(const AVFrame *frame)
{
    if (!m_session || !m_session->videoScaler || !m_videoFrameProvider || !frame) {
        return;
    }

    QImage image;
    QString scaleError;
    if (!m_session->videoScaler->convert(frame, &image, &scaleError)) {
        qWarning().noquote() << scaleError;
        return;
    }

    m_videoFrameProvider->updateFrame(image);
    QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore)]() {
        if (playerCore) {
            playerCore->notifyVideoFrameUpdated();
        }
    }, Qt::QueuedConnection);
}

bool OutputWorker::playAudioFrame(AVFrame *frame, qint64 ptsMs)
{
    if (!m_session || !m_session->audioResampler || !frame) {
        return true;
    }

    int convertedSamples = 0;
    QString resampleError;
    if (!m_session->audioResampler->convert(frame, &m_audioBuffer, &convertedSamples, &resampleError)) {
        qWarning().noquote() << resampleError;
        return false;
    }

    const int convertedBytes = m_audioBuffer.size();
    if (convertedBytes <= 0 || convertedSamples <= 0) {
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

    if (!m_session->audioOutput || !m_session->audioOutput->isOpen()) {
        return false;
    }

    m_session->audioOutput->cleanupProcessedBuffers();
    while (!m_session->stopRequested.load() && !m_session->seekRequested.load() && m_session->seekSerial.load() == m_observedSeekSerial && m_session->audioOutput->queuedAudioMs() > kMaxQueuedAudioMs) {
        m_session->audioOutput->cleanupProcessedBuffers();
        QThread::msleep(5);
    }

    if (m_session->stopRequested.load() || m_session->seekRequested.load() || m_session->seekSerial.load() != m_observedSeekSerial) {
        m_session->audioOutput->cleanupProcessedBuffers();
        return true;
    }

    if (!m_session->audioOutput->enqueueBuffer(m_audioBuffer.left(convertedBytes), convertedSamples)) {
        return false;
    }
    m_session->audioOutput->cleanupProcessedBuffers();
    const int queuedAfterWriteMs = m_session->audioOutput->queuedAudioMs();
    if (ptsMs >= 0) {
        const qint64 audiblePositionMs = std::max<qint64>(0, ptsMs + frameDurationMs - queuedAfterWriteMs);
        m_session->audioClockMs = audiblePositionMs;
        QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), audiblePositionMs]() {
            if (playerCore) {
                playerCore->updatePlaybackPosition(audiblePositionMs);
            }
        }, Qt::QueuedConnection);
    }

    return true;
}
