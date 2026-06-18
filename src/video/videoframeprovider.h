#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

class VideoFrameProvider : public QQuickImageProvider
{
public:
    VideoFrameProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    void updateFrame(const QImage &frame);
    void clearFrame();

private:
    QImage currentFrame() const;

    mutable QMutex m_mutex;
    QImage m_currentFrame;
};
