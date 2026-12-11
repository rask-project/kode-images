#include "SvgPreview.h"

#include "SvgModel.h"
#include "SvgSystem.h"

#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>

#include <memory>

namespace
{

// A zoom is drawn again this long after its last step.
constexpr qint32 settleDelay{100};
// Drawn past the view by this part of it on each side: scrolling that far draws nothing.
constexpr qreal marginPart{0.125};

} // namespace

SvgPreview::SvgPreview(QQuickItem *parent) : QQuickItem{parent}
{
    setFlag(ItemHasContents);
    m_settling.setSingleShot(true);
    m_settling.setInterval(settleDelay);
    connect(&m_settling, &QTimer::timeout, this, &QQuickItem::polish);
}

void SvgPreview::setModel(SvgModel *model)
{
    if (m_model == model) {
        return;
    }
    disconnect(m_drawing);
    m_model = model;
    if (model != nullptr) {
        m_drawing = connect(model, &SvgModel::drawingChanged, this, &SvgPreview::redraw);
    }
    emit modelChanged();
    redraw();
}

void SvgPreview::setZoom(qreal zoom)
{
    if (qFuzzyCompare(m_zoom, zoom)) {
        return;
    }
    m_zoom = zoom;
    emit zoomChanged();
    // Stretched meanwhile.
    m_settling.start();
    update();
}

void SvgPreview::setOrigin(QPointF origin)
{
    if (m_origin == origin) {
        return;
    }
    m_origin = origin;
    emit originChanged();
    polish();
    update();
}

void SvgPreview::setSystem(bool system)
{
    if (m_system == system) {
        return;
    }
    m_system = system;
    emit systemChanged();
    redraw();
}

void SvgPreview::redraw()
{
    m_flags |= Stale;
    polish();
    update();
}

void SvgPreview::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    polish();
}

void SvgPreview::updatePolish()
{
    if (m_model.isNull() || !m_model->ready() || window() == nullptr) {
        return;
    }
    const QRectF image{QPointF{}, m_model->imageSize() * m_zoom};
    const QRectF visible{QRectF{-m_origin, size()}.intersected(image)};
    if (visible.isEmpty()) {
        return;
    }
    const bool drawn{m_tileZoom > 0 && (m_flags & Stale) == 0U};
    if (drawn && (m_settling.isActive() || (qFuzzyCompare(m_tileZoom, m_zoom) && m_tileRect.contains(visible)))) {
        return;
    }
    const qreal margin{std::max(width(), height()) * marginPart};
    const QRectF area{QRectF{visible.adjusted(-margin, -margin, margin, margin).intersected(image).toAlignedRect()}};
    const qreal ratio{window()->effectiveDevicePixelRatio()};
    QImage tile;
    if (m_system) {
        tile = drawnBySystem(m_model->drawnText(), image.size(), area, ratio);
    }
    if (tile.isNull()) {
        tile = QImage{(area.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied};
        if (tile.isNull()) {
            return;
        }
        tile.fill(Qt::transparent);
        QPainter painter{&tile};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(ratio, ratio);
        painter.translate(-area.topLeft());
        m_model->render(painter, image);
    }
    m_tile = std::move(tile);
    m_tileRect = area;
    m_tileZoom = m_zoom;
    m_flags |= TileChanged;
    m_flags &= ~Stale;
    update();
}

QSGNode *SvgPreview::updatePaintNode(QSGNode *old, UpdatePaintNodeData * /*data*/)
{
    std::unique_ptr<QSGImageNode> node{static_cast<QSGImageNode *>(old)};
    if (m_tileZoom <= 0 || m_model.isNull() || !m_model->ready()) {
        return nullptr;
    }
    if (node == nullptr) {
        node.reset(window()->createImageNode());
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    if ((m_flags & TileChanged) != 0U) {
        node->setTexture(window()->createTextureFromImage(m_tile));
        // Its pixels are the texture's now.
        m_tile = QImage{};
        m_flags &= ~TileChanged;
    }
    if (node->texture() == nullptr) {
        return nullptr;
    }
    // While zooming, the last drawing stretched.
    const qreal stretch{m_zoom / m_tileZoom};
    node->setRect(QRectF{m_origin + (m_tileRect.topLeft() * stretch), m_tileRect.size() * stretch});
    return node.release();
}

SvgThumbnail::SvgThumbnail(QQuickItem *parent) : QQuickPaintedItem{parent}
{
    setAntialiasing(true);
}

void SvgThumbnail::setModel(SvgModel *model)
{
    if (m_model == model) {
        return;
    }
    disconnect(m_drawing);
    m_model = model;
    if (model != nullptr) {
        m_drawing = connect(model, &SvgModel::drawingChanged, this, [this] { update(); });
    }
    emit modelChanged();
    update();
}

void SvgThumbnail::paint(QPainter *painter)
{
    if (m_model.isNull() || !m_model->ready() || m_model->imageSize().isEmpty()) {
        return;
    }
    const QSizeF fitted{m_model->imageSize().scaled(size(), Qt::KeepAspectRatio)};
    painter->setRenderHint(QPainter::Antialiasing);
    m_model->render(
        *painter,
        QRectF{QPointF{(width() - fitted.width()) / 2, (height() - fitted.height()) / 2}, fitted}
    );
}
