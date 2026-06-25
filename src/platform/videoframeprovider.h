#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

// 保存最近一帧解码图像，既兼容旧的 image provider 取图方式，也给新的自定义渲染项提供共享帧缓存。
class VideoFrameProvider : public QQuickImageProvider
{
    Q_OBJECT

public:
    explicit VideoFrameProvider(QObject *parent = nullptr);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    void updateFrame(const QImage &frame);
    void clearFrame();
    QImage currentFrame() const;
    bool hasFrame() const;

signals:
    void frameUpdated();

private:
    mutable QMutex m_mutex;
    QImage m_currentFrame;
};