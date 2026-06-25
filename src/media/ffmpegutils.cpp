#include "ffmpegutils.h"

#include <QDebug>
#include <QStringList>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
}

namespace
{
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

QString channelLayoutString(const AVChannelLayout &layout)
{
    char buffer[128] = {};
    const int result = av_channel_layout_describe(&layout, buffer, sizeof(buffer));
    if (result < 0) {
        return QString();
    }

    return QString::fromUtf8(buffer);
}
}

QString ffmpegErrorString(int errorCode)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errorCode, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

QString metadataValue(const AVDictionary *metadata, const char *key)
{
    if (!metadata || !key) {
        return QString();
    }

    const AVDictionaryEntry *entry = av_dict_get(metadata, key, nullptr, 0);
    return entry && entry->value ? QString::fromUtf8(entry->value) : QString();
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