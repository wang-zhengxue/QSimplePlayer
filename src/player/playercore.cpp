#include "playercore.h"

#include "../platform/audiooutput.h"
#include "../platform/audioresampler.h"
#include "../media/decodeworker.h"
#include "../media/demuxworker.h"
#include "../media/ffmpegutils.h"
#include "../media/framequeue.h"
#include "../media/outputworker.h"
#include "../media/packetqueue.h"
#include "../media/playbacksession.h"
#include "../platform/videoscaler.h"
#include "../platform/videoframeprovider.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>
#include <QStringList>

#include <algorithm>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

namespace
{
constexpr bool kDecodeAudioForTest = true;
}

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
    m_session->audioPacketQueue = new PacketQueue;
    m_session->videoPacketQueue = new PacketQueue;
    m_session->audioFrameQueue = new FrameQueue(48);
    m_session->videoFrameQueue = new FrameQueue(24);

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
    if (m_session->videoCodecContext) {
        // 视频链路准备 RGB 输出转换器，后续每帧显示时统一通过 VideoScaler 转成 QImage。
        m_session->videoScaler = new VideoScaler;
        if (!m_session->videoScaler->open(m_session->videoCodecContext, errorMessage)) {
            return false;
        }
    }
    if (m_session->audioCodecContext) {
        // 音频链路统一转为 16-bit PCM，便于最终输出线程直接交给系统音频设备。
        const int targetChannels = m_session->audioCodecContext->ch_layout.nb_channels > 0
            ? m_session->audioCodecContext->ch_layout.nb_channels
            : 2;

        m_session->audioResampler = new AudioResampler;
        if (!m_session->audioResampler->open(m_session->audioCodecContext, targetChannels, errorMessage)) {
            return false;
        }

        m_session->audioOutput = new AudioOutput;
        if (!m_session->audioOutput->open(m_session->audioResampler->targetChannels(), kTargetAudioSampleRate, errorMessage)) {
            return false;
        }
    }
    return true;
}

void PlayerCore::closeSession()
{
    if (!m_session) {
        return;
    }

    // 释放顺序尽量遵循“先外设/句柄，再队列，再 FFmpeg 对象，再会话壳体”，避免悬垂引用。
    if (m_session->audioOutput) {
        m_session->audioOutput->close();
        delete m_session->audioOutput;
        m_session->audioOutput = nullptr;
    }
    delete m_session->audioPacketQueue;
    m_session->audioPacketQueue = nullptr;
    delete m_session->videoPacketQueue;
    m_session->videoPacketQueue = nullptr;
    delete m_session->audioFrameQueue;
    m_session->audioFrameQueue = nullptr;
    delete m_session->videoFrameQueue;
    m_session->videoFrameQueue = nullptr;
    if (m_session->videoScaler) {
        m_session->videoScaler->close();
        delete m_session->videoScaler;
        m_session->videoScaler = nullptr;
    }
    if (m_session->audioResampler) {
        m_session->audioResampler->close();
        delete m_session->audioResampler;
        m_session->audioResampler = nullptr;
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

    // 先发停止标记并唤醒所有队列，再等待线程退出，确保后台不再访问即将释放的会话资源。
    m_session->stopRequested = true;
    m_session->pauseRequested = false;
    m_session->seekRequested = false;
    m_session->seekSerial = 0;
    m_session->audioClockMs = -1;
    if (m_session->audioPacketQueue) {
        m_session->audioPacketQueue->abort();
    }
    if (m_session->videoPacketQueue) {
        m_session->videoPacketQueue->abort();
    }
    if (m_session->audioFrameQueue) {
        m_session->audioFrameQueue->abort();
    }
    if (m_session->videoFrameQueue) {
        m_session->videoFrameQueue->abort();
    }

    auto stopThread = [](QThread *&thread) {
        if (!thread) {
            return;
        }
        thread->quit();
        thread->wait();
        delete thread;
        thread = nullptr;
    };

    stopThread(m_demuxThread);
    stopThread(m_audioDecodeThread);
    stopThread(m_videoDecodeThread);
    stopThread(m_audioOutputThread);
    stopThread(m_videoOutputThread);

    m_demuxWorker = nullptr;
    m_audioDecodeWorker = nullptr;
    m_videoDecodeWorker = nullptr;
    m_audioOutputWorker = nullptr;
    m_videoOutputWorker = nullptr;
    m_runningPlaybackWorkers = 0;
    m_expectedPlaybackWorkers = 0;
    m_workersReachedEnd = 0;
    ++m_playbackRunId;
    m_demuxReachedEnd = false;
}

void PlayerCore::startPlaybackThread()
{
    if (!m_session || m_demuxThread || m_audioDecodeThread || m_videoDecodeThread || m_audioOutputThread || m_videoOutputThread) {
        return;
    }

    // 开播时重置所有线程控制标志和队列状态，避免沿用上一次暂停或 seek 请求。
    m_session->stopRequested = false;
    m_session->pauseRequested = false;
    m_session->seekRequested = false;
    m_demuxReachedEnd = false;
    m_runningPlaybackWorkers = 0;
    m_expectedPlaybackWorkers = 0;
    m_workersReachedEnd = 0;
    ++m_playbackRunId;
    if (m_session->audioPacketQueue) {
        delete m_session->audioPacketQueue;
        m_session->audioPacketQueue = new PacketQueue;
    }
    if (m_session->videoPacketQueue) {
        delete m_session->videoPacketQueue;
        m_session->videoPacketQueue = new PacketQueue;
    }
    if (m_session->audioFrameQueue) {
        delete m_session->audioFrameQueue;
        m_session->audioFrameQueue = new FrameQueue(48);
    }
    if (m_session->videoFrameQueue) {
        delete m_session->videoFrameQueue;
        m_session->videoFrameQueue = new FrameQueue(24);
    }

    const quint64 playbackRunId = m_playbackRunId;

    auto handleWorkerFinished = [this, playbackRunId](QThread *thread, bool reachedEnd) {
        if (playbackRunId != m_playbackRunId) {
            return;
        }

        if (reachedEnd) {
            ++m_workersReachedEnd;
            if (thread == m_demuxThread) {
                m_demuxReachedEnd = true;
            }
        }
        if (thread) {
            thread->quit();
        }

        --m_runningPlaybackWorkers;
        if (m_runningPlaybackWorkers > 0) {
            return;
        }

        // 后台线程全部结束后统一在主线程收口播放器状态，区分自然播完和中途停止两种场景。
        const bool finishedNaturally = m_demuxReachedEnd
            && m_session
            && !m_session->stopRequested.load()
            && m_expectedPlaybackWorkers > 0
            && m_workersReachedEnd == m_expectedPlaybackWorkers;
        if (finishedNaturally) {
            setPlaying(false);
            setState(PlayerTypes::PlayerState::Ended);
            setStatusText(QString());
        } else if (m_state == PlayerTypes::PlayerState::Playing) {
            setPlaying(false);
            setState(PlayerTypes::PlayerState::Stopped);
            setStatusText(QString());
        }
    };

    m_demuxThread = new QThread(this);
    m_demuxWorker = new DemuxWorker(m_session);
    m_demuxWorker->moveToThread(m_demuxThread);
    ++m_runningPlaybackWorkers;
    ++m_expectedPlaybackWorkers;
    connect(m_demuxThread, &QThread::started, m_demuxWorker, [this, handleWorkerFinished]() {
        m_demuxWorker->run();
        const bool reachedEnd = m_demuxWorker->reachedEnd();
        QMetaObject::invokeMethod(this, [this, handleWorkerFinished, reachedEnd]() {
            handleWorkerFinished(m_demuxThread, reachedEnd);
        }, Qt::QueuedConnection);
    });
    connect(m_demuxThread, &QThread::finished, m_demuxWorker, &QObject::deleteLater);
    connect(m_demuxThread, &QThread::finished, m_demuxThread, &QObject::deleteLater);
    connect(m_demuxThread, &QThread::finished, this, [this]() {
        m_demuxThread = nullptr;
        m_demuxWorker = nullptr;
    });

    if (m_session->audioCodecContext && m_session->audioStreamIndex >= 0) {
        m_audioDecodeThread = new QThread(this);
        m_audioDecodeWorker = new DecodeWorker(m_session, DecodeWorker::StreamType::Audio);
        m_audioDecodeWorker->moveToThread(m_audioDecodeThread);
        ++m_runningPlaybackWorkers;
        ++m_expectedPlaybackWorkers;
        connect(m_audioDecodeThread, &QThread::started, m_audioDecodeWorker, [this, handleWorkerFinished]() {
            m_audioDecodeWorker->run();
            const bool reachedEnd = m_audioDecodeWorker->reachedEnd();
            QMetaObject::invokeMethod(this, [this, handleWorkerFinished, reachedEnd]() {
                handleWorkerFinished(m_audioDecodeThread, reachedEnd);
            }, Qt::QueuedConnection);
        });
        connect(m_audioDecodeThread, &QThread::finished, m_audioDecodeWorker, &QObject::deleteLater);
        connect(m_audioDecodeThread, &QThread::finished, m_audioDecodeThread, &QObject::deleteLater);
        connect(m_audioDecodeThread, &QThread::finished, this, [this]() {
            m_audioDecodeThread = nullptr;
            m_audioDecodeWorker = nullptr;
        });

        m_audioOutputThread = new QThread(this);
        m_audioOutputWorker = new OutputWorker(this, m_session, m_videoFrameProvider, OutputWorker::StreamType::Audio);
        m_audioOutputWorker->moveToThread(m_audioOutputThread);
        ++m_runningPlaybackWorkers;
        ++m_expectedPlaybackWorkers;
        connect(m_audioOutputThread, &QThread::started, m_audioOutputWorker, [this, handleWorkerFinished]() {
            m_audioOutputWorker->run();
            const bool reachedEnd = m_audioOutputWorker->reachedEnd();
            QMetaObject::invokeMethod(this, [this, handleWorkerFinished, reachedEnd]() {
                handleWorkerFinished(m_audioOutputThread, reachedEnd);
            }, Qt::QueuedConnection);
        });
        connect(m_audioOutputThread, &QThread::finished, m_audioOutputWorker, &QObject::deleteLater);
        connect(m_audioOutputThread, &QThread::finished, m_audioOutputThread, &QObject::deleteLater);
        connect(m_audioOutputThread, &QThread::finished, this, [this]() {
            m_audioOutputThread = nullptr;
            m_audioOutputWorker = nullptr;
        });
    }

    if (m_session->videoCodecContext && m_session->videoStreamIndex >= 0) {
        m_videoDecodeThread = new QThread(this);
        m_videoDecodeWorker = new DecodeWorker(m_session, DecodeWorker::StreamType::Video);
        m_videoDecodeWorker->moveToThread(m_videoDecodeThread);
        ++m_runningPlaybackWorkers;
        ++m_expectedPlaybackWorkers;
        connect(m_videoDecodeThread, &QThread::started, m_videoDecodeWorker, [this, handleWorkerFinished]() {
            m_videoDecodeWorker->run();
            const bool reachedEnd = m_videoDecodeWorker->reachedEnd();
            QMetaObject::invokeMethod(this, [this, handleWorkerFinished, reachedEnd]() {
                handleWorkerFinished(m_videoDecodeThread, reachedEnd);
            }, Qt::QueuedConnection);
        });
        connect(m_videoDecodeThread, &QThread::finished, m_videoDecodeWorker, &QObject::deleteLater);
        connect(m_videoDecodeThread, &QThread::finished, m_videoDecodeThread, &QObject::deleteLater);
        connect(m_videoDecodeThread, &QThread::finished, this, [this]() {
            m_videoDecodeThread = nullptr;
            m_videoDecodeWorker = nullptr;
        });

        m_videoOutputThread = new QThread(this);
        m_videoOutputWorker = new OutputWorker(this, m_session, m_videoFrameProvider, OutputWorker::StreamType::Video);
        m_videoOutputWorker->moveToThread(m_videoOutputThread);
        ++m_runningPlaybackWorkers;
        ++m_expectedPlaybackWorkers;
        connect(m_videoOutputThread, &QThread::started, m_videoOutputWorker, [this, handleWorkerFinished]() {
            m_videoOutputWorker->run();
            const bool reachedEnd = m_videoOutputWorker->reachedEnd();
            QMetaObject::invokeMethod(this, [this, handleWorkerFinished, reachedEnd]() {
                handleWorkerFinished(m_videoOutputThread, reachedEnd);
            }, Qt::QueuedConnection);
        });
        connect(m_videoOutputThread, &QThread::finished, m_videoOutputWorker, &QObject::deleteLater);
        connect(m_videoOutputThread, &QThread::finished, m_videoOutputThread, &QObject::deleteLater);
        connect(m_videoOutputThread, &QThread::finished, this, [this]() {
            m_videoOutputThread = nullptr;
            m_videoOutputWorker = nullptr;
        });
    }

    m_demuxThread->start();
    if (m_audioDecodeThread) {
        m_audioDecodeThread->start();
    }
    if (m_audioOutputThread) {
        m_audioOutputThread->start();
    }
    if (m_videoDecodeThread) {
        m_videoDecodeThread->start();
    }
    if (m_videoOutputThread) {
        m_videoOutputThread->start();
    }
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

    if (m_demuxThread || m_audioDecodeThread || m_videoDecodeThread || m_audioOutputThread || m_videoOutputThread) {
        // 已有后台线程时说明当前只是暂停恢复，不必重建解码/输出线程。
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
    m_session->audioClockMs = -1;
    ++m_session->seekSerial;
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
    if (positionMs < 0) {
        positionMs = 0;
    }
    if (m_durationMs > 0) {
        positionMs = std::min(positionMs, m_durationMs);
    }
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
