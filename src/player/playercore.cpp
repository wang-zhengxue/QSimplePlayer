#include "playercore.h"

#include <QDebug>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
}

namespace
{
constexpr float kMinVolume = 0.0f;
constexpr float kMaxVolume = 1.0f;
constexpr float kMinPlaybackSpeed = 0.25f;
constexpr float kMaxPlaybackSpeed = 4.0f;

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
}

PlayerCore::PlayerCore(QObject *parent)
    : QObject(parent)
{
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

PlayerTypes::PlayerState PlayerCore::state() const
{
    return m_state;
}

void PlayerCore::openFileUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) {
        setStatusText(tr("无效的媒体地址"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    setState(PlayerTypes::PlayerState::Opening);
    setStatusText(tr("正在读取媒体信息"));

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

    const QByteArray inputPath = url.isLocalFile()
        ? QFile::encodeName(url.toLocalFile())
        : url.toString().toUtf8();

    AVFormatContext *formatContext = nullptr;
    int result = avformat_open_input(&formatContext, inputPath.constData(), nullptr, nullptr);
    if (result < 0) {
        setMediaSource(url);
        setMediaTitle(fallbackTitle);
        setMediaSubtitle(displaySource);
        setDurationMs(0);
        setPositionMs(0);
        setPlaying(false);
        setStatusText(tr("无法打开媒体: %1").arg(ffmpegErrorString(result)));
        setState(PlayerTypes::PlayerState::Error);
        qWarning().noquote() << "FFmpeg failed to open media:" << displaySource << ffmpegErrorString(result);
        return;
    }

    result = avformat_find_stream_info(formatContext, nullptr);
    if (result < 0) {
        avformat_close_input(&formatContext);
        setMediaSource(url);
        setMediaTitle(fallbackTitle);
        setMediaSubtitle(displaySource);
        setDurationMs(0);
        setPositionMs(0);
        setPlaying(false);
        setStatusText(tr("无法读取媒体信息: %1").arg(ffmpegErrorString(result)));
        setState(PlayerTypes::PlayerState::Error);
        qWarning().noquote() << "FFmpeg failed to read stream info:" << displaySource << ffmpegErrorString(result);
        return;
    }

    av_dump_format(formatContext, 0, inputPath.constData(), 0);
    logStreamInfo(formatContext);

    const QString metadataTitle = metadataValue(formatContext->metadata, "title");
    const QString formatName = formatContext->iformat && formatContext->iformat->long_name
        ? QString::fromUtf8(formatContext->iformat->long_name)
        : (formatContext->iformat && formatContext->iformat->name
            ? QString::fromUtf8(formatContext->iformat->name)
            : QString());
    const qint64 durationMs = formatContext->duration != AV_NOPTS_VALUE
        ? static_cast<qint64>(formatContext->duration / (AV_TIME_BASE / 1000))
        : 0;
    const QString bitrateText = formatContext->bit_rate > 0
        ? QStringLiteral("%1 kb/s").arg(formatContext->bit_rate / 1000)
        : QString();

    QStringList subtitleParts;
    if (!formatName.isEmpty()) {
        subtitleParts << formatName;
    }
    subtitleParts << QStringLiteral("%1 stream(s)").arg(formatContext->nb_streams);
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

    qInfo().noquote() << "FFmpeg media opened:" << displaySource;
    qInfo().noquote() << "Title:" << mediaTitle();
    qInfo().noquote() << "Subtitle:" << mediaSubtitle();
    qInfo().noquote() << "Duration(ms):" << durationMs;

    avformat_close_input(&formatContext);
}

void PlayerCore::clearMedia()
{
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
    if (m_mediaSource.isEmpty()) {
        setStatusText(tr("请先打开媒体文件"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    setPlaying(true);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Playing);
}

void PlayerCore::pause()
{
    if (m_mediaSource.isEmpty()) {
        setStatusText(tr("当前没有可暂停的媒体"));
        setState(PlayerTypes::PlayerState::Error);
        return;
    }

    setPlaying(false);
    setStatusText(QString());
    setState(PlayerTypes::PlayerState::Paused);
}

void PlayerCore::stop()
{
    if (m_mediaSource.isEmpty()) {
        setStatusText(tr("当前没有可停止的媒体"));
        setState(PlayerTypes::PlayerState::Error);
        return;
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
