#include "playercore.h"

#include "../video/videoframeprovider.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QStringList>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <list>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/imgutils.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace
{
constexpr float kMinVolume = 0.0f;
constexpr float kMaxVolume = 1.0f;
constexpr float kMinPlaybackSpeed = 0.25f;
constexpr float kMaxPlaybackSpeed = 4.0f;
constexpr int kTargetAudioSampleRate = 48000;
constexpr AVSampleFormat kTargetAudioSampleFormat = AV_SAMPLE_FMT_S16;
constexpr AVPixelFormat kTargetVideoPixelFormat = AV_PIX_FMT_RGB24;
constexpr bool kDecodeAudioForTest = true;

QString ffmpegErrorString(int errorCode)
{
    // FFmpeg 大多数 API 都通过负数错误码反馈问题，这里统一转成可读文本。
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errorCode, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

QString codecTypeString(AVMediaType mediaType)
{
    switch (mediaType) {
    case AVMEDIA_TYPE_VIDEO:
        return QStringLiteral("video");
    case AVMEDIA_TYPE_AUDIO:
        return QStringLiteral("audio");
    case AVMEDIA_TYPE_SUBTITLE:
        return QStringLiteral("subtitle");
    case AVMEDIA_TYPE_DATA:
        return QStringLiteral("data");
    case AVMEDIA_TYPE_ATTACHMENT:
        return QStringLiteral("attachment");
    default:
        return QStringLiteral("unknown");
    }
}

QString metadataValue(const AVDictionary *metadata, const char *key)
{
    if (!metadata || !key) {
        return QString();
    }

    const AVDictionaryEntry *entry = av_dict_get(metadata, key, nullptr, 0);
    return entry && entry->value ? QString::fromUtf8(entry->value) : QString();
}

QString channelLayoutString(const AVChannelLayout &layout)
{
    char buffer[128] = {};
    const int result = av_channel_layout_describe(&layout, buffer, sizeof(buffer));
    if (result < 0) {
        return QString();
    }

    return QString::fromUtf8(buffer);
}

void logStreamInfo(const AVFormatContext *formatContext)
{
    if (!formatContext) {
        return;
    }

    // 额外打印每条流的关键信息，方便排查“能打开但没有声音/画面”的问题。
    qInfo().noquote() << "FFmpeg detected" << formatContext->nb_streams << "stream(s).";
    for (unsigned int i = 0; i < formatContext->nb_streams; ++i) {
        const AVStream *stream = formatContext->streams[i];
        const AVCodecParameters *codecParameters = stream ? stream->codecpar : nullptr;
        if (!codecParameters) {
            continue;
        }

        QStringList parts;
        parts << QStringLiteral("stream #%1").arg(i);
        parts << codecTypeString(codecParameters->codec_type);
        parts << QString::fromUtf8(avcodec_get_name(codecParameters->codec_id));

        if (codecParameters->codec_type == AVMEDIA_TYPE_VIDEO) {
            parts << QStringLiteral("%1x%2").arg(codecParameters->width).arg(codecParameters->height);
            if (stream->avg_frame_rate.num > 0 && stream->avg_frame_rate.den > 0) {
                const double fps = av_q2d(stream->avg_frame_rate);
                parts << QStringLiteral("%1 fps").arg(QString::number(fps, 'f', 2));
            }
        } else if (codecParameters->codec_type == AVMEDIA_TYPE_AUDIO) {
            parts << QStringLiteral("%1 Hz").arg(codecParameters->sample_rate);
            if (codecParameters->ch_layout.nb_channels > 0) {
                const QString layout = channelLayoutString(codecParameters->ch_layout);
                parts << QStringLiteral("%1 ch").arg(codecParameters->ch_layout.nb_channels);
                if (!layout.isEmpty()) {
                    parts << layout;
                }
            }
        }

        const QString language = metadataValue(stream->metadata, "language");
        if (!language.isEmpty()) {
            parts << QStringLiteral("lang=%1").arg(language);
        }

        qInfo().noquote() << parts.join(QStringLiteral(" | "));
    }
}

double streamPtsSeconds(const AVFrame *frame, const AVStream *stream)
{
    if (!frame || !stream) {
        return -1.0;
    }

    const int64_t pts = frame->best_effort_timestamp != AV_NOPTS_VALUE
        ? frame->best_effort_timestamp
        : frame->pts;
    if (pts == AV_NOPTS_VALUE) {
        return -1.0;
    }

    return pts * av_q2d(stream->time_base);
}

double streamFrameDurationSeconds(const AVFrame *frame, const AVStream *stream)
{
    if (frame && frame->duration > 0 && stream) {
        return frame->duration * av_q2d(stream->time_base);
    }

    if (stream && stream->avg_frame_rate.num > 0 && stream->avg_frame_rate.den > 0) {
        return av_q2d(av_inv_q(stream->avg_frame_rate));
    }

    if (stream && stream->r_frame_rate.num > 0 && stream->r_frame_rate.den > 0) {
        return av_q2d(av_inv_q(stream->r_frame_rate));
    }

    return 1.0 / 30.0;
}
}

struct PlayerCore::PlaybackSession
{
    // PlaybackSession 表示“当前已打开媒体”的全部底层资源。
    // 只要切换媒体，就整体销毁并重建，避免旧状态残留。
    QString sourcePath;
    AVFormatContext *formatContext = nullptr;
    AVCodecContext *videoCodecContext = nullptr;
    AVCodecContext *audioCodecContext = nullptr;
    SwsContext *swsContext = nullptr;
    SwrContext *swrContext = nullptr;
    AVFrame *decodeFrame = nullptr;
    AVFrame *rgbFrame = nullptr;
    AVPacket *packet = nullptr;
    int videoStreamIndex = -1;
    int audioStreamIndex = -1;
    QByteArray videoBuffer;
    QByteArray audioBuffer;
    int targetAudioChannels = 2;
    std::atomic<bool> stopRequested = false;
    std::atomic<bool> pauseRequested = false;
    std::atomic<bool> seekRequested = false;
    std::atomic<qint64> pendingSeekMs = 0;

#ifdef Q_OS_WIN
    HWAVEOUT waveOut = nullptr;
#endif
};

class PlaybackWorker : public QObject
{
    Q_OBJECT

public:
    PlaybackWorker(PlayerCore *playerCore,
                   PlayerCore::PlaybackSession *session,
                   VideoFrameProvider *videoFrameProvider)
        : m_playerCore(playerCore)
        , m_session(session)
        , m_videoFrameProvider(videoFrameProvider)
    {
    }

public slots:
    void run()
    {
        if (!m_playerCore || !m_session || !m_session->formatContext || !m_session->packet || !m_session->decodeFrame) {
            emit finished(false);
            return;
        }

        // 播放线程负责串行读取 demux 后的数据包，并分别送入音频/视频解码链路。
        bool reachedEnd = false;
        double lastVideoPts = 0.0;
        resetPlaybackClock();

        while (!m_session->stopRequested.load()) {
            if (m_session->pauseRequested.load()) {
                // 暂停并不销毁线程，只让解码循环短暂休眠，恢复时成本更低。
                QThread::msleep(300);
                continue;
            }

            if (m_session->seekRequested.exchange(false)) {
                // seek 由 UI 线程写入目标位置，真正执行放在播放线程里，避免与解码上下文并发冲突。
                applySeek(m_session->pendingSeekMs.load());
                lastVideoPts = 0.0;
                resetPlaybackClock();
            }

            const int readResult = av_read_frame(m_session->formatContext, m_session->packet);
            if (readResult == AVERROR_EOF) {
                reachedEnd = true;
                break;
            }
            if (readResult < 0) {
                qWarning().noquote() << "FFmpeg read frame failed:" << ffmpegErrorString(readResult);
                break;
            }

            AVCodecContext *codecContext = nullptr;
            AVStream *stream = nullptr;
            const bool isVideoPacket = m_session->packet->stream_index == m_session->videoStreamIndex;
            const bool isAudioPacket = m_session->packet->stream_index == m_session->audioStreamIndex;

            if (isVideoPacket) {
                codecContext = m_session->videoCodecContext;
                stream = m_session->formatContext->streams[m_session->videoStreamIndex];
            } else if (isAudioPacket) {
                if (!kDecodeAudioForTest) {
                    // 临时测试模式：完全跳过音频解码和输出，只观察视频解码/显示是否仍然卡顿。
                    av_packet_unref(m_session->packet);
                    continue;
                }
                codecContext = m_session->audioCodecContext;
                stream = m_session->formatContext->streams[m_session->audioStreamIndex];
            } else {
                av_packet_unref(m_session->packet);
                continue;
            }

            const int sendResult = avcodec_send_packet(codecContext, m_session->packet);
            av_packet_unref(m_session->packet);
            if (sendResult < 0) {
                qWarning().noquote() << "FFmpeg send packet failed:" << ffmpegErrorString(sendResult);
                continue;
            }

            if (!receiveDecodedFrames(codecContext, stream, isVideoPacket, isAudioPacket, lastVideoPts)) {
                break;
            }
        }

        if (reachedEnd && !m_session->stopRequested.load()) {
            // demux 到 EOF 后，解码器内部仍可能缓存 B 帧或重排序后的尾帧；
            // 这里显式送入空包做 drain，确保最后几帧也能走完整的显示与通知链路。
            if (m_session->videoCodecContext && m_session->videoStreamIndex >= 0) {
                AVStream *videoStream = m_session->formatContext->streams[m_session->videoStreamIndex];
                drainDecoder(m_session->videoCodecContext, videoStream, true, false, lastVideoPts);
            }
            if (m_session->audioCodecContext && m_session->audioStreamIndex >= 0) {
                AVStream *audioStream = m_session->formatContext->streams[m_session->audioStreamIndex];
                drainDecoder(m_session->audioCodecContext, audioStream, false, true, lastVideoPts);
            }
        }

#ifdef Q_OS_WIN
        cleanupAudioBuffers(true);
#endif

        emit finished(reachedEnd);
    }

signals:
    void finished(bool reachedEnd);

private:
    bool receiveDecodedFrames(AVCodecContext *codecContext,
                              AVStream *stream,
                              bool isVideoPacket,
                              bool isAudioPacket,
                              double &lastVideoPts,
                              bool *decoderExhausted = nullptr)
    {
        while (!m_session->stopRequested.load()) {
            const int receiveResult = avcodec_receive_frame(codecContext, m_session->decodeFrame);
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

            const bool handled = handleDecodedFrame(m_session->decodeFrame, stream, isVideoPacket, isAudioPacket, lastVideoPts);
            av_frame_unref(m_session->decodeFrame);
            if (m_session->seekRequested.load() && !m_session->stopRequested.load()) {
                return true;
            }
            if (!handled) {
                m_session->stopRequested = true;
                return false;
            }
        }

        return false;
    }

    bool handleDecodedFrame(AVFrame *frame,
                            AVStream *stream,
                            bool isVideoPacket,
                            bool isAudioPacket,
                            double &lastVideoPts)
    {
        double ptsSeconds = streamPtsSeconds(frame, stream);

        if (isVideoPacket) {
            const double frameDurationSeconds = streamFrameDurationSeconds(frame, stream);
            if (ptsSeconds < 0.0 || ptsSeconds + 0.0005 < m_nextVideoPtsSeconds) {
                ptsSeconds = m_nextVideoPtsSeconds;
            }

            const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
            if (!waitForVideoPresentation(ptsSeconds)) {
                return false;
            }

            // 有音频流时，waveOut 写入会天然按音频设备节奏阻塞，视频帧不再额外等待；
            // 纯视频媒体才使用视频 PTS 等待。缺失可靠 PTS 时用帧时长兜底推进。
            QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), ptsMs]() {
                if (playerCore) {
                    playerCore->updatePlaybackPosition(ptsMs);
                }
            }, Qt::QueuedConnection);

            presentVideoFrame(frame, ptsSeconds, lastVideoPts);
            lastVideoPts = ptsSeconds;
            m_nextVideoPtsSeconds = ptsSeconds + frameDurationSeconds;
            return true;
        }

        const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
        if (ptsSeconds >= 0.0) {
            // 音频链路本身会因设备写入或静音休眠而阻塞，因此这里仍沿用原来的位置刷新时机。
            QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), ptsMs]() {
                if (playerCore) {
                    playerCore->updatePlaybackPosition(ptsMs);
                }
            }, Qt::QueuedConnection);
        }

        if (isAudioPacket) {
            return playAudioFrame(frame);
        }

        return true;
    }

    bool drainDecoder(AVCodecContext *codecContext,
                      AVStream *stream,
                      bool isVideoPacket,
                      bool isAudioPacket,
                      double &lastVideoPts)
    {
        if (!codecContext || !stream) {
            return true;
        }

        const int sendResult = avcodec_send_packet(codecContext, nullptr);
        if (sendResult < 0 && sendResult != AVERROR_EOF) {
            qWarning().noquote() << "FFmpeg drain decoder failed:" << ffmpegErrorString(sendResult);
            return false;
        }

        bool decoderExhausted = false;
        while (!m_session->stopRequested.load()) {
            if (!receiveDecodedFrames(codecContext,
                                      stream,
                                      isVideoPacket,
                                      isAudioPacket,
                                      lastVideoPts,
                                      &decoderExhausted)) {
                return false;
            }
            if (decoderExhausted) {
                return true;
            }
        }

        return false;
    }

    void resetPlaybackClock()
    {
        m_playbackClock.invalidate();
        m_playbackClockBasePtsSeconds = -1.0;
        m_accumulatedPausedMs = 0;
        m_pauseStartedElapsedMs = 0;
        m_pauseAccountingActive = false;
        m_nextVideoPtsSeconds = 0.0;
    }

    qint64 playbackElapsedMs()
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

    void updatePauseAccounting()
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

    bool waitForVideoPresentation(double ptsSeconds)
    {
        if (!m_session || ptsSeconds < 0.0) {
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

        const double relativePtsSeconds = std::max(0.0, ptsSeconds - m_playbackClockBasePtsSeconds);
        const qint64 targetPresentationMs = static_cast<qint64>(relativePtsSeconds * 1000.0 / speed);

        while (!m_session->stopRequested.load()) {
            if (m_session->seekRequested.load()) {
                return false;
            }

            updatePauseAccounting();
            const qint64 remainingMs = targetPresentationMs - playbackElapsedMs();
            if (remainingMs <= 0) {
                return true;
            }

            QThread::msleep(static_cast<unsigned long>(std::min<qint64>(remainingMs, 10)));
        }

        return false;
    }

    void applySeek(qint64 positionMs)
    {
        if (!m_session || !m_session->formatContext) {
            return;
        }

        // seek 后必须清空编解码器内部缓存，否则旧帧可能在跳转后继续被吐出来。
        const int64_t seekTarget = positionMs * (AV_TIME_BASE / 1000);
        av_seek_frame(m_session->formatContext, -1, seekTarget, AVSEEK_FLAG_BACKWARD);

        if (m_session->videoCodecContext) {
            avcodec_flush_buffers(m_session->videoCodecContext);
        }
        if (m_session->audioCodecContext) {
            avcodec_flush_buffers(m_session->audioCodecContext);
        }
    }

    void presentVideoFrame(const AVFrame *frame, double ptsSeconds, double lastVideoPts)
    {
        if (!m_session || !m_session->swsContext || !m_videoFrameProvider || !frame || !m_session->videoCodecContext) {
            return;
        }

        // 解码出的原始像素格式不一定适合 QImage 直接显示，因此先统一转换成 RGB24。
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

        Q_UNUSED(ptsSeconds)
        Q_UNUSED(lastVideoPts)
    }

#ifdef Q_OS_WIN
    struct PendingAudioBuffer
    {
        QByteArray data;
        WAVEHDR header = {};
        int sampleCount = 0;
        bool prepared = false;
    };

    int queuedAudioMs() const
    {
        int queuedSamples = 0;
        for (const PendingAudioBuffer &buffer : m_pendingAudioBuffers) {
            queuedSamples += buffer.sampleCount;
        }
        return queuedSamples * 1000 / kTargetAudioSampleRate;
    }

    void cleanupAudioBuffers(bool force)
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
    bool playAudioFrame(AVFrame *frame)
    {
        if (!m_session || !m_session->swrContext || !frame) {
            return true;
        }

        // 统一把音频重采样到固定输出格式，降低不同媒体参数对后续输出设备的影响。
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

        m_session->audioBuffer.resize(outputBytes);
        uint8_t *outputData[1] = {
            reinterpret_cast<uint8_t *>(m_session->audioBuffer.data())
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

        if (m_playerCore->muted() || m_playerCore->volume() <= 0.0f) {
            // 静音时仍然按音频时长休眠，保证音视频时间线继续推进，而不是“解码跑飞”。
            QThread::msleep(static_cast<unsigned long>(std::max(1, convertedSamples * 1000 / kTargetAudioSampleRate)));
            return true;
        }

        // 当前实现直接在 PCM 样本上做线性缩放，逻辑简单，也便于后续替换成更细致的混音方案。
        auto *samples = reinterpret_cast<int16_t *>(m_session->audioBuffer.data());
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
        if (queuedAudioMs() > kMaxQueuedAudioMs) {
            // 当前播放 worker 同时负责视频解码，音频队列过满时不能在这里等待，
            // 否则视频包会被音频输出阻塞而出现画面卡顿。先丢掉过量音频帧，保证画面连续。
            return true;
        }

        m_pendingAudioBuffers.emplace_back();
        PendingAudioBuffer &pendingBuffer = m_pendingAudioBuffers.back();
        pendingBuffer.data = m_session->audioBuffer.left(convertedBytes);
        pendingBuffer.sampleCount = convertedSamples;
        pendingBuffer.header.lpData = pendingBuffer.data.data();
        pendingBuffer.header.dwBufferLength = static_cast<DWORD>(pendingBuffer.data.size());

        MMRESULT prepareResult = waveOutPrepareHeader(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
        if (prepareResult != MMSYSERR_NOERROR) {
            m_pendingAudioBuffers.pop_back();
            return false;
        }
        pendingBuffer.prepared = true;

        MMRESULT writeResult = waveOutWrite(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
        if (writeResult != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(m_session->waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
            m_pendingAudioBuffers.pop_back();
            return false;
        }
        cleanupAudioBuffers(false);
#else
        QThread::msleep(static_cast<unsigned long>(std::max(1, convertedSamples * 1000 / kTargetAudioSampleRate)));
#endif

        return true;
    }

    QPointer<PlayerCore> m_playerCore;
    PlayerCore::PlaybackSession *m_session = nullptr;
    VideoFrameProvider *m_videoFrameProvider = nullptr;
    QElapsedTimer m_playbackClock;
    double m_playbackClockBasePtsSeconds = -1.0;
    qint64 m_accumulatedPausedMs = 0;
    qint64 m_pauseStartedElapsedMs = 0;
    bool m_pauseAccountingActive = false;
    double m_nextVideoPtsSeconds = 0.0;
#ifdef Q_OS_WIN
    static constexpr int kMaxQueuedAudioMs = 240;
    std::list<PendingAudioBuffer> m_pendingAudioBuffers;
#endif
};

PlayerCore::PlayerCore(QObject *parent)
    : QObject(parent)
{
}

PlayerCore::~PlayerCore()
{
    stopPlaybackThread();
    closeSession();
}

QString PlayerCore::mediaTitle() const
{
    return m_mediaTitle;
}

QString PlayerCore::mediaSubtitle() const
{
    return m_mediaSubtitle;
}

QUrl PlayerCore::mediaSource() const
{
    return m_mediaSource;
}

QString PlayerCore::mediaSourceDisplay() const
{
    if (m_mediaSource.isLocalFile()) {
        return m_mediaSource.toLocalFile();
    }

    return m_mediaSource.toString();
}

QString PlayerCore::stateLabel() const
{
    switch (m_state) {
    case PlayerTypes::PlayerState::Idle:
        return tr("等待打开");
    case PlayerTypes::PlayerState::Opening:
        return tr("正在打开");
    case PlayerTypes::PlayerState::Playing:
        return tr("播放中");
    case PlayerTypes::PlayerState::Paused:
        return tr("已暂停");
    case PlayerTypes::PlayerState::Stopped:
        return tr("已停止");
    case PlayerTypes::PlayerState::Buffering:
        return tr("缓冲中");
    case PlayerTypes::PlayerState::Ended:
        return tr("播放结束");
    case PlayerTypes::PlayerState::Error:
        return tr("打开失败");
    }

    return tr("未知状态");
}

QString PlayerCore::statusText() const
{
    return m_statusText;
}

bool PlayerCore::playing() const
{
    return m_playing;
}

bool PlayerCore::muted() const
{
    return m_muted;
}

float PlayerCore::volume() const
{
    return m_volume;
}

float PlayerCore::playbackSpeed() const
{
    return m_playbackSpeed;
}

qint64 PlayerCore::positionMs() const
{
    return m_positionMs;
}

qint64 PlayerCore::durationMs() const
{
    return m_durationMs;
}

qint64 PlayerCore::videoFrameToken() const
{
    return m_videoFrameToken;
}

PlayerTypes::PlayerState PlayerCore::state() const
{
    return m_state;
}

void PlayerCore::setVideoFrameProvider(VideoFrameProvider *videoFrameProvider)
{
    m_videoFrameProvider = videoFrameProvider;
}

bool PlayerCore::prepareSession(const QUrl &url, QString *errorMessage)
{
    // 每次重新打开媒体前，先确保旧会话已完全释放。
    closeSession();
    m_session = new PlaybackSession;

    m_session->sourcePath = url.isLocalFile() ? url.toLocalFile() : url.toString();
    const QByteArray inputPath = url.isLocalFile()
        ? QFile::encodeName(m_session->sourcePath)
        : m_session->sourcePath.toUtf8();

    int result = avformat_open_input(&m_session->formatContext, inputPath.constData(), nullptr, nullptr);
    if (result < 0) {
        if (errorMessage) {
            *errorMessage = tr("无法打开媒体: %1").arg(ffmpegErrorString(result));
        }
        return false;
    }

    result = avformat_find_stream_info(m_session->formatContext, nullptr);
    if (result < 0) {
        if (errorMessage) {
            *errorMessage = tr("无法读取媒体信息: %1").arg(ffmpegErrorString(result));
        }
        return false;
    }

    av_dump_format(m_session->formatContext, 0, inputPath.constData(), 0);
    logStreamInfo(m_session->formatContext);

    m_session->videoStreamIndex = av_find_best_stream(m_session->formatContext, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    m_session->audioStreamIndex = av_find_best_stream(m_session->formatContext, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);

    if (m_session->videoStreamIndex < 0 && m_session->audioStreamIndex < 0) {
        if (errorMessage) {
            *errorMessage = tr("媒体中未找到可播放的音频或视频流");
        }
        return false;
    }

    auto openCodec = [&](int streamIndex, AVCodecContext **codecContext) -> bool {
        if (streamIndex < 0) {
            return true;
        }

        // 这里按流分别建立 codec context，便于后续视频和音频独立解码/清空缓存。
        AVStream *stream = m_session->formatContext->streams[streamIndex];
        const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!codec) {
            if (errorMessage) {
                *errorMessage = tr("未找到解码器: %1").arg(QString::fromUtf8(avcodec_get_name(stream->codecpar->codec_id)));
            }
            return false;
        }

        *codecContext = avcodec_alloc_context3(codec);
        if (!*codecContext) {
            if (errorMessage) {
                *errorMessage = tr("解码器上下文分配失败");
            }
            return false;
        }

        int openResult = avcodec_parameters_to_context(*codecContext, stream->codecpar);
        if (openResult < 0) {
            if (errorMessage) {
                *errorMessage = tr("解码器参数复制失败: %1").arg(ffmpegErrorString(openResult));
            }
            return false;
        }

        openResult = avcodec_open2(*codecContext, codec, nullptr);
        if (openResult < 0) {
            if (errorMessage) {
                *errorMessage = tr("解码器打开失败: %1").arg(ffmpegErrorString(openResult));
            }
            return false;
        }

        return true;
    };

    if (!openCodec(m_session->videoStreamIndex, &m_session->videoCodecContext)) {
        return false;
    }

    if (kDecodeAudioForTest && !openCodec(m_session->audioStreamIndex, &m_session->audioCodecContext)) {
        return false;
    }

    m_session->decodeFrame = av_frame_alloc();
    m_session->rgbFrame = av_frame_alloc();
    m_session->packet = av_packet_alloc();
    if (!m_session->decodeFrame || !m_session->rgbFrame || !m_session->packet) {
        if (errorMessage) {
            *errorMessage = tr("FFmpeg 帧或数据包分配失败");
        }
        return false;
    }

    if (m_session->videoCodecContext) {
        // 视频链路准备 RGB 输出缓冲区，后续每帧解码后可直接转成 QImage。
        m_session->swsContext = sws_getContext(
            m_session->videoCodecContext->width,
            m_session->videoCodecContext->height,
            m_session->videoCodecContext->pix_fmt,
            m_session->videoCodecContext->width,
            m_session->videoCodecContext->height,
            kTargetVideoPixelFormat,
            SWS_BILINEAR,
            nullptr,
            nullptr,
            nullptr);

        if (!m_session->swsContext) {
            if (errorMessage) {
                *errorMessage = tr("视频缩放上下文创建失败");
            }
            return false;
        }

        const int imageSize = av_image_get_buffer_size(
            kTargetVideoPixelFormat,
            m_session->videoCodecContext->width,
            m_session->videoCodecContext->height,
            1);
        if (imageSize <= 0) {
            if (errorMessage) {
                *errorMessage = tr("视频帧缓冲区大小计算失败");
            }
            return false;
        }

        m_session->videoBuffer.resize(imageSize);
        av_image_fill_arrays(
            m_session->rgbFrame->data,
            m_session->rgbFrame->linesize,
            reinterpret_cast<uint8_t *>(m_session->videoBuffer.data()),
            kTargetVideoPixelFormat,
            m_session->videoCodecContext->width,
            m_session->videoCodecContext->height,
            1);
    }

    if (m_session->audioCodecContext) {
        // 音频链路统一转为 16-bit PCM，便于直接交给系统音频输出。
        const int targetChannels = m_session->audioCodecContext->ch_layout.nb_channels > 0
            ? m_session->audioCodecContext->ch_layout.nb_channels
            : 2;
        m_session->targetAudioChannels = std::max(1, targetChannels);

        AVChannelLayout outputLayout;
        av_channel_layout_default(&outputLayout, m_session->targetAudioChannels);

        const int swrResult = swr_alloc_set_opts2(
            &m_session->swrContext,
            &outputLayout,
            kTargetAudioSampleFormat,
            kTargetAudioSampleRate,
            &m_session->audioCodecContext->ch_layout,
            m_session->audioCodecContext->sample_fmt,
            m_session->audioCodecContext->sample_rate,
            0,
            nullptr);
        av_channel_layout_uninit(&outputLayout);

        if (swrResult < 0 || !m_session->swrContext) {
            if (errorMessage) {
                *errorMessage = tr("音频重采样上下文创建失败: %1").arg(ffmpegErrorString(swrResult));
            }
            return false;
        }

        const int initResult = swr_init(m_session->swrContext);
        if (initResult < 0) {
            if (errorMessage) {
                *errorMessage = tr("音频重采样初始化失败: %1").arg(ffmpegErrorString(initResult));
            }
            return false;
        }

#ifdef Q_OS_WIN
        WAVEFORMATEX waveFormat = {};
        waveFormat.wFormatTag = WAVE_FORMAT_PCM;
        waveFormat.nChannels = static_cast<WORD>(m_session->targetAudioChannels);
        waveFormat.nSamplesPerSec = kTargetAudioSampleRate;
        waveFormat.wBitsPerSample = 16;
        waveFormat.nBlockAlign = static_cast<WORD>(waveFormat.nChannels * waveFormat.wBitsPerSample / 8);
        waveFormat.nAvgBytesPerSec = waveFormat.nSamplesPerSec * waveFormat.nBlockAlign;
        waveFormat.cbSize = 0;

        const MMRESULT waveResult = waveOutOpen(&m_session->waveOut, WAVE_MAPPER, &waveFormat, 0, 0, CALLBACK_NULL);
        if (waveResult != MMSYSERR_NOERROR) {
            if (errorMessage) {
                *errorMessage = tr("音频输出设备打开失败");
            }
            return false;
        }
#endif
    }

    return true;
}

void PlayerCore::closeSession()
{
    if (!m_session) {
        return;
    }

    // 释放顺序尽量遵循“先外设/句柄，再 FFmpeg 对象，再会话壳体”，避免悬垂引用。
#ifdef Q_OS_WIN
    if (m_session->waveOut) {
        waveOutReset(m_session->waveOut);
        waveOutClose(m_session->waveOut);
        m_session->waveOut = nullptr;
    }
#endif

    if (m_session->packet) {
        av_packet_free(&m_session->packet);
    }
    if (m_session->decodeFrame) {
        av_frame_free(&m_session->decodeFrame);
    }
    if (m_session->rgbFrame) {
        av_frame_free(&m_session->rgbFrame);
    }
    if (m_session->swsContext) {
        sws_freeContext(m_session->swsContext);
    }
    if (m_session->swrContext) {
        swr_free(&m_session->swrContext);
    }
    if (m_session->videoCodecContext) {
        avcodec_free_context(&m_session->videoCodecContext);
    }
    if (m_session->audioCodecContext) {
        avcodec_free_context(&m_session->audioCodecContext);
    }
    if (m_session->formatContext) {
        avformat_close_input(&m_session->formatContext);
    }

    delete m_session;
    m_session = nullptr;
}

void PlayerCore::stopPlaybackThread()
{
    if (!m_session) {
        return;
    }

    // 先发停止标记，再等待线程退出，确保后台不再访问即将释放的会话资源。
    m_session->stopRequested = true;
    m_session->pauseRequested = false;

    if (m_playbackThread) {
        m_playbackThread->quit();
        m_playbackThread->wait();
        delete m_playbackThread;
        m_playbackThread = nullptr;
    }

    m_playbackWorker = nullptr;
}

void PlayerCore::startPlaybackThread()
{
    if (!m_session || m_playbackThread) {
        return;
    }

    // 开播时重置所有线程控制标志，避免沿用上一次暂停或 seek 请求。
    m_session->stopRequested = false;
    m_session->pauseRequested = false;
    m_session->seekRequested = false;

    m_playbackThread = new QThread(this);
    m_playbackWorker = new PlaybackWorker(this, m_session, m_videoFrameProvider);
    m_playbackWorker->moveToThread(m_playbackThread);

    connect(m_playbackThread, &QThread::started, m_playbackWorker, &PlaybackWorker::run);
    connect(m_playbackWorker, &PlaybackWorker::finished, this, [this](bool reachedEnd) {
        // 后台线程结束时统一在主线程收口播放器状态，区分自然播完和中途停止两种场景。
        if (reachedEnd) {
            setPlaying(false);
            setState(PlayerTypes::PlayerState::Ended);
            setStatusText(QString());
        } else if (m_state == PlayerTypes::PlayerState::Playing) {
            setPlaying(false);
            setState(PlayerTypes::PlayerState::Stopped);
            setStatusText(QString());
        }

        if (m_playbackThread) {
            m_playbackThread->quit();
        }
    });
    connect(m_playbackWorker, &PlaybackWorker::finished, m_playbackWorker, &QObject::deleteLater);
    connect(m_playbackThread, &QThread::finished, m_playbackThread, &QObject::deleteLater);
    connect(m_playbackThread, &QThread::finished, this, [this]() {
        m_playbackThread = nullptr;
        m_playbackWorker = nullptr;
    });

    m_playbackThread->start();
}

void PlayerCore::openFileUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) {
        setStatusText(tr("无效的媒体地址"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    // 先准备 UI 兜底文案。即使媒体最终打开失败，界面也能显示明确的来源信息。
    const QString displaySource = url.toString(QUrl::PreferLocalFile);
    const QFileInfo fileInfo(url.toLocalFile());
    const QString fallbackTitle = fileInfo.fileName().isEmpty() ? displaySource : fileInfo.fileName();

    if (url.isLocalFile() && !fileInfo.exists()) {
        setMediaSource(url);
        setMediaTitle(fallbackTitle);
        setMediaSubtitle(displaySource);
        setDurationMs(0);
        setPositionMs(0);
        setPlaying(false);
        setStatusText(tr("媒体文件不存在"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    stopPlaybackThread();

    // 打开流程先进入 Opening，等 prepareSession 完整成功后再切回可播放状态。
    setState(PlayerTypes::PlayerState::Opening);
    setStatusText(tr("正在读取媒体信息"));

    QString errorMessage;
    if (!prepareSession(url, &errorMessage)) {
        setMediaSource(url);
        setMediaTitle(fallbackTitle);
        setMediaSubtitle(displaySource);
        setDurationMs(0);
        setPositionMs(0);
        setPlaying(false);
        setStatusText(errorMessage);
        setState(PlayerTypes::PlayerState::Error);
        closeSession();
        return;
    }

    const QString metadataTitle = metadataValue(m_session->formatContext->metadata, "title");
    const QString formatName = m_session->formatContext->iformat && m_session->formatContext->iformat->long_name
        ? QString::fromUtf8(m_session->formatContext->iformat->long_name)
        : (m_session->formatContext->iformat && m_session->formatContext->iformat->name
            ? QString::fromUtf8(m_session->formatContext->iformat->name)
            : QString());
    const qint64 durationMs = m_session->formatContext->duration != AV_NOPTS_VALUE
        ? static_cast<qint64>(m_session->formatContext->duration / (AV_TIME_BASE / 1000))
        : 0;
    const QString bitrateText = m_session->formatContext->bit_rate > 0
        ? QStringLiteral("%1 kb/s").arg(m_session->formatContext->bit_rate / 1000)
        : QString();

    QStringList subtitleParts;
    if (!formatName.isEmpty()) {
        subtitleParts << formatName;
    }
    subtitleParts << QStringLiteral("%1 stream(s)").arg(m_session->formatContext->nb_streams);
    if (!bitrateText.isEmpty()) {
        subtitleParts << bitrateText;
    }

    setMediaSource(url);
    setMediaTitle(metadataTitle.isEmpty() ? fallbackTitle : metadataTitle);
    setMediaSubtitle(subtitleParts.join(QStringLiteral(" | ")));
    setDurationMs(durationMs);
    setPositionMs(0);
    setPlaying(false);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Stopped);

    if (m_videoFrameProvider) {
        // 重新打开媒体时先清空上一条媒体的最后一帧，避免 UI 短暂显示旧画面。
        m_videoFrameProvider->clearFrame();
        notifyVideoFrameUpdated();
    }

    qInfo().noquote() << "FFmpeg media opened:" << displaySource;
    qInfo().noquote() << "Title:" << mediaTitle();
    qInfo().noquote() << "Subtitle:" << mediaSubtitle();
    qInfo().noquote() << "Duration(ms):" << durationMs;
}

void PlayerCore::clearMedia()
{
    stopPlaybackThread();
    closeSession();

    if (m_videoFrameProvider) {
        // clearMedia 代表回到“没有任何媒体”的初始态，因此预览画面也一并清掉。
        m_videoFrameProvider->clearFrame();
        notifyVideoFrameUpdated();
    }

    setMediaSource(QUrl());
    setMediaTitle(QString());
    setMediaSubtitle(QString());
    setDurationMs(0);
    setPositionMs(0);
    setPlaying(false);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Idle);
}

void PlayerCore::play()
{
    if (m_mediaSource.isEmpty() || !m_session) {
        setStatusText(tr("请先打开媒体文件"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    if (m_playbackThread) {
        // 已有线程时说明当前只是暂停恢复，不必重建解码线程。
        m_session->pauseRequested = false;
    } else {
        startPlaybackThread();
    }

    setPlaying(true);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Playing);
}

void PlayerCore::pause()
{
    if (m_mediaSource.isEmpty() || !m_session) {
        setStatusText(tr("当前没有可暂停的媒体"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    m_session->pauseRequested = true;
    setPlaying(false);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Paused);
}

void PlayerCore::stop()
{
    if (m_mediaSource.isEmpty() || !m_session) {
        setStatusText(tr("当前没有可停止的媒体"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    stopPlaybackThread();
    // stop 不是 clear：媒体仍然保留，只是回到起点，方便用户再次播放。
    seekSession(0);

    if (m_videoFrameProvider) {
        m_videoFrameProvider->clearFrame();
        notifyVideoFrameUpdated();
    }

    setPlaying(false);
    setPositionMs(0);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Stopped);
}

void PlayerCore::seek(qint64 positionMs)
{
    if (positionMs < 0) {
        positionMs = 0;
    }

    if (m_durationMs > 0) {
        positionMs = std::min(positionMs, m_durationMs);
    }

    setPositionMs(positionMs);

    if (!m_session) {
        return;
    }

    // UI 线程只记录 seek 意图；真正操作 FFmpeg 上下文由播放线程串行消费。
    m_session->pendingSeekMs = positionMs;
    m_session->seekRequested = true;
}

void PlayerCore::setVolume(float volume)
{
    const float clampedVolume = std::clamp(volume, kMinVolume, kMaxVolume);
    if (qFuzzyCompare(m_volume, clampedVolume)) {
        return;
    }

    m_volume = clampedVolume;
    emit volumeChanged();
}

void PlayerCore::setMuted(bool muted)
{
    if (m_muted == muted) {
        return;
    }

    m_muted = muted;
    emit mutedChanged();
}

void PlayerCore::setPlaybackSpeed(float playbackSpeed)
{
    const float clampedSpeed = std::clamp(playbackSpeed, kMinPlaybackSpeed, kMaxPlaybackSpeed);
    if (qFuzzyCompare(m_playbackSpeed, clampedSpeed)) {
        return;
    }

    m_playbackSpeed = clampedSpeed;
    emit playbackSpeedChanged();
}

void PlayerCore::seekSession(qint64 positionMs)
{
    if (!m_session || !m_session->formatContext) {
        return;
    }

    const int64_t seekTarget = positionMs * (AV_TIME_BASE / 1000);
    av_seek_frame(m_session->formatContext, -1, seekTarget, AVSEEK_FLAG_BACKWARD);

    if (m_session->videoCodecContext) {
        avcodec_flush_buffers(m_session->videoCodecContext);
    }
    if (m_session->audioCodecContext) {
        avcodec_flush_buffers(m_session->audioCodecContext);
    }
}

void PlayerCore::notifyVideoFrameUpdated()
{
    // QML Image 对 image provider 的同一路径有缓存倾向，
    // 通过变更 token 拼接到 URL 上，可以强制界面重新请求最新帧。
    setVideoFrameToken(m_videoFrameToken + 1);
}

void PlayerCore::updatePlaybackPosition(qint64 positionMs)
{
    setPositionMs(positionMs);
}

void PlayerCore::setMediaTitle(const QString &mediaTitle)
{
    if (m_mediaTitle == mediaTitle) {
        return;
    }

    m_mediaTitle = mediaTitle;
    emit mediaTitleChanged();
}

void PlayerCore::setMediaSubtitle(const QString &mediaSubtitle)
{
    if (m_mediaSubtitle == mediaSubtitle) {
        return;
    }

    m_mediaSubtitle = mediaSubtitle;
    emit mediaSubtitleChanged();
}

void PlayerCore::setMediaSource(const QUrl &mediaSource)
{
    if (m_mediaSource == mediaSource) {
        return;
    }

    m_mediaSource = mediaSource;
    emit mediaSourceChanged();
}

void PlayerCore::setPlaying(bool playing)
{
    if (m_playing == playing) {
        return;
    }

    m_playing = playing;
    emit playingChanged();
}

void PlayerCore::setPositionMs(qint64 positionMs)
{
    if (m_positionMs == positionMs) {
        return;
    }

    m_positionMs = positionMs;
    emit positionMsChanged();
}

void PlayerCore::setDurationMs(qint64 durationMs)
{
    if (m_durationMs == durationMs) {
        return;
    }

    m_durationMs = durationMs;
    emit durationMsChanged();
}

void PlayerCore::setVideoFrameToken(qint64 videoFrameToken)
{
    if (m_videoFrameToken == videoFrameToken) {
        return;
    }

    m_videoFrameToken = videoFrameToken;
    emit videoFrameTokenChanged();
}

void PlayerCore::setState(PlayerTypes::PlayerState state)
{
    if (m_state == state) {
        return;
    }

    m_state = state;
    emit stateChanged();
}

void PlayerCore::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

#include "playercore.moc"

















