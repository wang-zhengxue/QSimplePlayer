#include "videoframeitem.h"

#include "videoframeprovider.h"

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

namespace
{
constexpr QRgb kBackgroundColor = 0xFF050817;
constexpr QRgb kAccentColor = 0xFF41CD52;
}

VideoFrameItem::VideoFrameItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

VideoFrameItem::~VideoFrameItem() = default;

QObject *VideoFrameItem::frameProvider() const
{
    return m_frameProvider;
}

void VideoFrameItem::setFrameProvider(QObject *frameProvider)
{
    auto *typedProvider = qobject_cast<VideoFrameProvider *>(frameProvider);
    if (m_frameProvider == typedProvider) {
        return;
    }

    if (m_frameUpdatedConnection) {
        QObject::disconnect(m_frameUpdatedConnection);
    }

    m_frameProvider = typedProvider;
    if (m_frameProvider) {
        // 渲染项始终在 GUI 线程收帧更新信号，避免播放线程直接触碰场景图对象。
        m_frameUpdatedConnection = connect(m_frameProvider,
                                           &VideoFrameProvider::frameUpdated,
                                           this,
                                           &VideoFrameItem::handleFrameUpdated,
                                           Qt::QueuedConnection);
    } else {
        m_frameUpdatedConnection = QMetaObject::Connection();
    }

    updateHasFrameState();
    update();
    emit frameProviderChanged();
}

bool VideoFrameItem::hasFrame() const
{
    return m_hasFrame;
}

QSGNode *VideoFrameItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (!window()) {
        if(node != nullptr) delete node;
        return nullptr;
    }

    const QSize itemSize = boundingRect().size().toSize();
    if (itemSize.width() <= 0 || itemSize.height() <= 0) {
        if(node != nullptr) delete node;
        return nullptr;
    }

    const qreal devicePixelRatio = window()->effectiveDevicePixelRatio();
    const QImage displayImage = buildDisplayImage(itemSize, devicePixelRatio);
    QSGTexture *texture = window()->createTextureFromImage(displayImage, QQuickWindow::TextureCanUseAtlas);
    if (!texture) {
        if(node != nullptr) delete node;
        return nullptr;
    }

    // 这里直接重建纹理节点，避免在场景图线程里一边复用节点、一边手动释放旧纹理，
    // 把 setTexture() 推进悬空指针或重复释放路径。
    if(node == nullptr) {
        node = new QSGSimpleTextureNode;
    }
    if(node == nullptr) {
        qCritical() << "[VideoFrameItem::updatePaintNode] node == nullptr, create node fail!";
        return nullptr;
    }
    node->setTexture(texture);
    node->setOwnsTexture(true);
    node->setRect(boundingRect());
    return node;
}

void VideoFrameItem::handleFrameUpdated()
{
    updateHasFrameState();
    update();
}

void VideoFrameItem::updateHasFrameState()
{
    const bool hasFrameNow = m_frameProvider && m_frameProvider->hasFrame();
    if (m_hasFrame == hasFrameNow) {
        return;
    }

    m_hasFrame = hasFrameNow;
    emit hasFrameChanged();
}

QImage VideoFrameItem::buildDisplayImage(const QSize &itemSize, qreal devicePixelRatio) const
{
    if (!m_frameProvider) {
        return buildPlaceholderImage(itemSize, devicePixelRatio);
    }

    const QImage frame = m_frameProvider->currentFrame();
    if (frame.isNull()) {
        return buildPlaceholderImage(itemSize, devicePixelRatio);
    }

    const QSize pixelSize(qMax(1, qRound(itemSize.width() * devicePixelRatio)),
                          qMax(1, qRound(itemSize.height() * devicePixelRatio)));
    QImage canvas(pixelSize, QImage::Format_RGBA8888_Premultiplied);
    canvas.setDevicePixelRatio(devicePixelRatio);
    canvas.fill(QColor::fromRgba(kBackgroundColor));

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QSizeF scaledSize = frame.size().scaled(itemSize, Qt::KeepAspectRatio);
    const QRectF targetRect((itemSize.width() - scaledSize.width()) * 0.5,
                            (itemSize.height() - scaledSize.height()) * 0.5,
                            scaledSize.width(),
                            scaledSize.height());
    painter.drawImage(targetRect, frame);
    painter.end();
    return canvas;
}

QImage VideoFrameItem::buildPlaceholderImage(const QSize &itemSize, qreal devicePixelRatio) const
{
    const QSize pixelSize(qMax(1, qRound(itemSize.width() * devicePixelRatio)),
                          qMax(1, qRound(itemSize.height() * devicePixelRatio)));
    QImage placeholder(pixelSize, QImage::Format_RGBA8888_Premultiplied);
    placeholder.setDevicePixelRatio(devicePixelRatio);
    placeholder.fill(QColor::fromRgba(kBackgroundColor));

    QPainter painter(&placeholder);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QColor::fromRgba(kAccentColor));

    QFont titleFont = painter.font();
    titleFont.setBold(true);
    titleFont.setPixelSize(22);
    painter.setFont(titleFont);
    painter.drawText(QRectF(0, itemSize.height() * 0.38, itemSize.width(), 28),
                     Qt::AlignHCenter,
                     QStringLiteral("No Video Frame"));

    QFont bodyFont = painter.font();
    bodyFont.setBold(false);
    bodyFont.setPixelSize(13);
    painter.setFont(bodyFont);
    painter.setPen(QColor(QStringLiteral("#AAB4C8")));
    painter.drawText(QRectF(24, itemSize.height() * 0.48, itemSize.width() - 48, 42),
                     Qt::AlignHCenter | Qt::TextWordWrap,
                     QStringLiteral("等待解码输出首帧"));
    painter.end();
    return placeholder;
}
