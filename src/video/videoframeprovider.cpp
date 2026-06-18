#include "videoframeprovider.h"

#include <QColor>
#include <QPainter>

VideoFrameProvider::VideoFrameProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage VideoFrameProvider::requestImage(const QString &, QSize *size, const QSize &requestedSize)
{
    QImage frame = currentFrame();

    if (frame.isNull()) {
        const QSize fallbackSize = requestedSize.isValid() ? requestedSize : QSize(1280, 720);
        QImage placeholder(fallbackSize, QImage::Format_RGB32);
        placeholder.fill(QColor(QStringLiteral("#050817")));

        QPainter painter(&placeholder);
        painter.setPen(QColor(QStringLiteral("#41CD52")));
        painter.drawText(placeholder.rect(), Qt::AlignCenter, QStringLiteral("No Video Frame"));
        painter.end();

        if (size) {
            *size = placeholder.size();
        }
        return placeholder;
    }

    if (requestedSize.isValid() && frame.size() != requestedSize) {
        frame = frame.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    if (size) {
        *size = frame.size();
    }

    return frame;
}

void VideoFrameProvider::updateFrame(const QImage &frame)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_currentFrame = frame;
}

void VideoFrameProvider::clearFrame()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_currentFrame = QImage();
}

QImage VideoFrameProvider::currentFrame() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_currentFrame;
}
