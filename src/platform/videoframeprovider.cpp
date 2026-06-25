#include "videoframeprovider.h"

#include <QColor>
#include <QMutexLocker>
#include <QPainter>

VideoFrameProvider::VideoFrameProvider(QObject *parent)
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::Flags())
{
    setParent(parent);
}

QImage VideoFrameProvider::requestImage(const QString &, QSize *size, const QSize &requestedSize)
{
    QImage frame = currentFrame();

    if (frame.isNull()) {
        // 在首帧尚未到达或媒体已清空时，返回占位图，避免 QML 侧出现空白或尺寸抖动。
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
    // 这里只保存一张“最新帧”，不做历史缓存，降低内存占用和同步复杂度。
    {
        QMutexLocker lock(&m_mutex);
        m_currentFrame = frame;
    }
    emit frameUpdated();
}

void VideoFrameProvider::clearFrame()
{
    {
        QMutexLocker lock(&m_mutex);
        m_currentFrame = QImage();
    }
    emit frameUpdated();
}

QImage VideoFrameProvider::currentFrame() const
{
    // 返回副本可以避免调用方拿到内部共享对象后跨线程继续读写。
    QMutexLocker lock(&m_mutex);
    return m_currentFrame;
}

bool VideoFrameProvider::hasFrame() const
{
    QMutexLocker lock(&m_mutex);
    return !m_currentFrame.isNull();
}