#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

// 保存最近一帧解码图像，供 QML 通过 image provider 拉取显示。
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
