#pragma once

#include <QMetaObject>
#include <QPointer>
#include <QQuickItem>

#include <qqmlintegration.h>

class QObject;
class VideoFrameProvider;
class QSGNode;

// 自定义视频显示项，直接把最新帧上传为场景图纹理，减少 QML Image + URL 刷新带来的额外开销。
class VideoFrameItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject *frameProvider READ frameProvider WRITE setFrameProvider NOTIFY frameProviderChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit VideoFrameItem(QQuickItem *parent = nullptr);
    ~VideoFrameItem() override;

    QObject *frameProvider() const;
    void setFrameProvider(QObject *frameProvider);
    bool hasFrame() const;

signals:
    void frameProviderChanged();
    void hasFrameChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *updatePaintNodeData) override;

private:
    void handleFrameUpdated();
    void updateHasFrameState();

    QImage buildDisplayImage(const QSize &itemSize, qreal devicePixelRatio) const;
    QImage buildPlaceholderImage(const QSize &itemSize, qreal devicePixelRatio) const;

    QPointer<VideoFrameProvider> m_frameProvider;
    QMetaObject::Connection m_frameUpdatedConnection;
    bool m_hasFrame = false;
};
