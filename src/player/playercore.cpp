#include "playercore.h"

#include "../video/videoframeprovider.h"

#include <QDebug>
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

QString ffmpegErrorString(int errorCode)
{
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
        return 0.0;
    }

    const int64_t pts = frame->best_effort_timestamp != AV_NOPTS_VALUE
        ? frame->best_effort_timestamp
        : frame->pts;
    if (pts == AV_NOPTS_VALUE) {
        return 0.0;
    }

    return pts * av_q2d(stream->time_base);
}
}

struct PlayerCore::PlaybackSession
{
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

        bool reachedEnd = false;
        double lastVideoPts = 0.0;

        while (!m_session->stopRequested.load()) {
            if (m_session->pauseRequested.load()) {
                QThread::msleep(20);
                continue;
            }

            if (m_session->seekRequested.exchange(false)) {
                applySeek(m_session->pendingSeekMs.load());
                lastVideoPts = 0.0;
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

            while (!m_session->stopRequested.load()) {
                const int receiveResult = avcodec_receive_frame(codecContext, m_session->decodeFrame);
                if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                    break;
                }
                if (receiveResult < 0) {
                    qWarning().noquote() << "FFmpeg receive frame failed:" << ffmpegErrorString(receiveResult);
                    break;
                }

                const double ptsSeconds = streamPtsSeconds(m_session->decodeFrame, stream);
                const qint64 ptsMs = static_cast<qint64>(ptsSeconds * 1000.0);
                QMetaObject::invokeMethod(m_playerCore, [playerCore = QPointer<PlayerCore>(m_playerCore), ptsMs]() {
                    if (playerCore) {
                        playerCore->updatePlaybackPosition(ptsMs);
                    }
                }, Qt::QueuedConnection);

                if (isVideoPacket) {
                    presentVideoFrame(m_session->decodeFrame, ptsSeconds, lastVideoPts);
                    lastVideoPts = ptsSeconds;
                } else if (isAudioPacket) {
                    if (!playAudioFrame(m_session->decodeFrame)) {
                        m_session->stopRequested = true;
                        break;
                    }
                }

                av_frame_unref(m_session->decodeFrame);
            }
        }

        emit finished(reachedEnd);
    }

signals:
    void finished(bool reachedEnd);

private:
    void applySeek(qint64 positionMs)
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

    void presentVideoFrame(const AVFrame *frame, double ptsSeconds, double lastVideoPts)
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

        if (ptsSeconds > 0.0 && m_playerCore->playbackSpeed() > 0.0f) {
            const double frameDelta = ptsSeconds - lastVideoPts;
            if (frameDelta > 0.0) {
                const auto sleepMs = static_cast<int>(std::clamp(frameDelta * 1000.0 / m_playerCore->playbackSpeed(), 0.0, 80.0));
                if (sleepMs > 0) {
                    QThread::msleep(static_cast<unsigned long>(sleepMs));
                }
            }
        }
    }

    bool playAudioFrame(AVFrame *frame)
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
            QThread::msleep(static_cast<unsigned long>(std::max(1, convertedSamples * 1000 / kTargetAudioSampleRate)));
            return true;
        }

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

        WAVEHDR header = {};
        header.lpData = m_session->audioBuffer.data();
        header.dwBufferLength = static_cast<DWORD>(convertedBytes);

        MMRESULT prepareResult = waveOutPrepareHeader(m_session->waveOut, &header, sizeof(header));
        if (prepareResult != MMSYSERR_NOERROR) {
            return false;
        }

        MMRESULT writeResult = waveOutWrite(m_session->waveOut, &header, sizeof(header));
        if (writeResult != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(m_session->waveOut, &header, sizeof(header));
            return false;
        }

        while ((header.dwFlags & WHDR_DONE) == 0 && !m_session->stopRequested.load()) {
            QThread::msleep(2);
        }

        // 停止播放时不能在缓冲区仍由 waveOut 持有时直接反准备，
        // 否则很容易在底层音频驱动里触发非法访问。
        // 这里先主动 reset 设备，让当前缓冲区回到已完成状态，再执行 unprepare。
        if ((header.dwFlags & WHDR_DONE) == 0) {
            waveOutReset(m_session->waveOut);
            while ((header.dwFlags & WHDR_DONE) == 0) {
                QThread::msleep(1);
            }
        }

        waveOutUnprepareHeader(m_session->waveOut, &header, sizeof(header));
#else
        QThread::msleep(static_cast<unsigned long>(std::max(1, convertedSamples * 1000 / kTargetAudioSampleRate)));
#endif

        return true;
    }

    QPointer<PlayerCore> m_playerCore;
    PlayerCore::PlaybackSession *m_session = nullptr;
    VideoFrameProvider *m_videoFrameProvider = nullptr;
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

    if (!openCodec(m_session->audioStreamIndex, &m_session->audioCodecContext)) {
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

    m_session->stopRequested = false;
    m_session->pauseRequested = false;
    m_session->seekRequested = false;

    m_playbackThread = new QThread(this);
    m_playbackWorker = new PlaybackWorker(this, m_session, m_videoFrameProvider);
    m_playbackWorker->moveToThread(m_playbackThread);

    connect(m_playbackThread, &QThread::started, m_playbackWorker, &PlaybackWorker::run);
    connect(m_playbackWorker, &PlaybackWorker::finished, this, [this](bool reachedEnd) {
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
