#include "videoscaler.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace
{
constexpr AVPixelFormat kTargetVideoPixelFormat = AV_PIX_FMT_RGB24;
}

VideoScaler::~VideoScaler()
{
    close();
}

bool VideoScaler::open(AVCodecContext *codecContext, QString *errorMessage)
{
    close();

    if (!codecContext) {
        setError(errorMessage, QStringLiteral("视频解码器上下文无效"));
        return false;
    }

    m_rgbFrame = av_frame_alloc();
    if (!m_rgbFrame) {
        setError(errorMessage, QStringLiteral("视频帧缓冲区分配失败"));
        return false;
    }

    m_swsContext = sws_getContext(
        codecContext->width,
        codecContext->height,
        codecContext->pix_fmt,
        codecContext->width,
        codecContext->height,
        kTargetVideoPixelFormat,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr);
    if (!m_swsContext) {
        setError(errorMessage, QStringLiteral("视频缩放上下文创建失败"));
        close();
        return false;
    }

    const int imageSize = av_image_get_buffer_size(
        kTargetVideoPixelFormat,
        codecContext->width,
        codecContext->height,
        1);
    if (imageSize <= 0) {
        setError(errorMessage, QStringLiteral("视频帧缓冲区大小计算失败"));
        close();
        return false;
    }

    m_width = codecContext->width;
    m_height = codecContext->height;
    m_videoBuffer.resize(imageSize);
    av_image_fill_arrays(
        m_rgbFrame->data,
        m_rgbFrame->linesize,
        reinterpret_cast<uint8_t *>(m_videoBuffer.data()),
        kTargetVideoPixelFormat,
        m_width,
        m_height,
        1);
    return true;
}

void VideoScaler::close()
{
    if (m_rgbFrame) {
        av_frame_free(&m_rgbFrame);
    }
    if (m_swsContext) {
        sws_freeContext(m_swsContext);
        m_swsContext = nullptr;
    }
    m_videoBuffer.clear();
    m_width = 0;
    m_height = 0;
}

bool VideoScaler::convert(const AVFrame *frame, QImage *image, QString *errorMessage)
{
    if (!frame || !image || !m_swsContext || !m_rgbFrame || m_width <= 0 || m_height <= 0) {
        setError(errorMessage, QStringLiteral("视频缩放输入无效"));
        return false;
    }

    sws_scale(
        m_swsContext,
        frame->data,
        frame->linesize,
        0,
        m_height,
        m_rgbFrame->data,
        m_rgbFrame->linesize);

    QImage scaledImage(
        reinterpret_cast<const uchar *>(m_rgbFrame->data[0]),
        m_width,
        m_height,
        m_rgbFrame->linesize[0],
        QImage::Format_RGB888);
    *image = scaledImage.copy();
    return true;
}

void VideoScaler::setError(QString *errorMessage, const QString &message) const
{
    if (errorMessage) {
        *errorMessage = message;
    }
}
