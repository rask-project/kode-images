#include "SvgPreview.h"

#include "ImageOps.h"

#include <Kode/Sdk/Files.h>

#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>

#include <memory>

namespace
{

// Read again this long after the last edit.
constexpr qint32 readDelay{120};
// A zoom is drawn again this long after its last step.
constexpr qint32 settleDelay{100};
// Drawn past the view by this part of it on each side: scrolling that far draws nothing.
constexpr qreal marginPart{0.125};

} // namespace

SvgPreview::SvgPreview(QQuickItem *parent) : QQuickItem{parent}
{
    setFlag(ItemHasContents);
    m_reading.setSingleShot(true);
    m_reading.setInterval(readDelay);
    connect(&m_reading, &QTimer::timeout, this, &SvgPreview::read);
    m_settling.setSingleShot(true);
    m_settling.setInterval(settleDelay);
    connect(&m_settling, &QTimer::timeout, this, &QQuickItem::polish);
    connect(&m_renderer, &QSvgRenderer::repaintNeeded, this, &SvgPreview::redraw);
}

void SvgPreview::setDocument(kode::sdk::DocumentRef *document)
{
    if (m_document == document) {
        return;
    }
    disconnect(m_changed);
    m_document = document;
    if (document != nullptr) {
        m_changed = connect(document, &kode::sdk::DocumentRef::changed, &m_reading, qOverload<>(&QTimer::start));
    }
    emit documentChanged();
    m_selected = -1;
    m_hidden.clear();
    read();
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

void SvgPreview::read()
{
    m_reading.stop();
    m_text = m_document.isNull() ? QString{} : m_document->text();
    m_version = m_document.isNull() ? -1 : m_document->version();
    auto source{svg::parse(m_text)};
    if (!source) {
        // Drawn as it last was, while the text is being typed.
        m_error = source.error();
        emit sourceChanged();
        return;
    }
    m_error.clear();
    m_source = std::move(*source);
    m_hidden.removeIf([this](qint32 index) { return index >= m_source.elements.size(); });
    if (m_selected >= m_source.elements.size()) {
        m_selected = -1;
    }
    draw();
}

void SvgPreview::draw()
{
    m_renderer.load(svg::drawn(m_text, m_source, m_hidden));
    m_size = m_renderer.isValid() ? QSizeF{m_renderer.defaultSize()} : QSizeF{};
    if (m_renderer.isValid() && m_size.isEmpty()) {
        m_size = m_renderer.viewBoxF().size();
    }
    emit sourceChanged();
    emit selectionChanged();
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
    const QRectF image{QPointF{}, m_size * m_zoom};
    const QRectF visible{QRectF{-m_origin, size()}.intersected(image)};
    if (!m_renderer.isValid() || visible.isEmpty() || window() == nullptr) {
        return;
    }
    const bool drawn{m_tileZoom > 0 && (m_flags & Stale) == 0U};
    if (drawn && (m_settling.isActive() || (qFuzzyCompare(m_tileZoom, m_zoom) && m_tileRect.contains(visible)))) {
        return;
    }
    const qreal margin{std::max(width(), height()) * marginPart};
    const QRectF area{QRectF{visible.adjusted(-margin, -margin, margin, margin).intersected(image).toAlignedRect()}};
    const qreal ratio{window()->effectiveDevicePixelRatio()};
    QImage tile{(area.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied};
    if (tile.isNull()) {
        return;
    }
    tile.fill(Qt::transparent);
    {
        QPainter painter{&tile};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(ratio, ratio);
        painter.translate(-area.topLeft());
        painter.scale(m_zoom, m_zoom);
        m_renderer.render(&painter, QRectF{QPointF{}, m_size});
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
    if (m_tileZoom <= 0 || !m_renderer.isValid()) {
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

QVariantList SvgPreview::layers() const
{
    QVariantList layers;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (!element.selectable()) {
            continue;
        }
        layers.append(QVariantMap{
            {QStringLiteral("index"), index},
            {QStringLiteral("label"), element.label},
            {QStringLiteral("name"), element.name},
            {QStringLiteral("depth"), element.depth},
            {QStringLiteral("hidden"), m_hidden.contains(index)},
        });
    }
    return layers;
}

QVariantList SvgPreview::colors() const
{
    QVariantList colors;
    for (const QColor &color : svg::colors(m_text, m_source)) {
        colors.append(color);
    }
    return colors;
}

void SvgPreview::setSelected(qint32 selected)
{
    if (m_selected == selected || selected >= m_source.elements.size()) {
        return;
    }
    m_selected = selected;
    emit selectionChanged();
}

QRectF SvgPreview::selectedArea() const
{
    return areaOf(m_selected);
}

QString SvgPreview::selectedName() const
{
    if (m_selected < 0) {
        return {};
    }
    const svg::Element &element{m_source.elements.at(m_selected)};
    return element.label == element.name ? element.name : QStringLiteral("%1 · %2").arg(element.name, element.label);
}

QString SvgPreview::declared(const QString &property) const
{
    return m_selected < 0 ? QString{} : svg::declared(m_text, m_source.elements.at(m_selected), property);
}

QPointF SvgPreview::inViewBox(QPointF point) const
{
    const QRectF box{m_renderer.viewBoxF()};
    return {box.x() + (point.x() * box.width() / m_size.width()), box.y() + (point.y() * box.height() / m_size.height())};
}

QRectF SvgPreview::areaOf(qint32 index) const
{
    if (index < 0 || !m_renderer.isValid() || m_size.isEmpty()) {
        return {};
    }
    const QString &id{m_source.elements.at(index).id};
    if (!m_renderer.elementExists(id)) {
        return {};
    }
    const QRectF inBox{m_renderer.transformForElement(id).mapRect(m_renderer.boundsOnElement(id))};
    const QRectF box{m_renderer.viewBoxF()};
    const qreal sx{m_size.width() / box.width()};
    const qreal sy{m_size.height() / box.height()};
    return {(inBox.x() - box.x()) * sx, (inBox.y() - box.y()) * sy, inBox.width() * sx, inBox.height() * sy};
}

qint32 SvgPreview::elementAt(QPointF point)
{
    if (!m_renderer.isValid() || m_size.isEmpty()) {
        return -1;
    }
    return svg::elementAt(m_renderer, m_source, inViewBox(point), m_zoom * m_size.width() / m_renderer.viewBoxF().width());
}

void SvgPreview::selectParent()
{
    if (m_selected < 0) {
        return;
    }
    qint32 parent{m_source.elements.at(m_selected).parent};
    while (parent >= 0 && !m_source.elements.at(parent).selectable()) {
        parent = m_source.elements.at(parent).parent;
    }
    setSelected(parent);
}

void SvgPreview::apply(QList<svg::TextEdit> edits)
{
    if (m_document.isNull() || edits.isEmpty()) {
        return;
    }
    QList<kode::sdk::Edit> made;
    made.reserve(edits.size());
    for (svg::TextEdit &edit : edits) {
        made.emplace_back(kode::sdk::Edit{.position = edit.position, .count = edit.count, .text = std::move(edit.text)});
    }
    if (m_document->applyEdits(made, m_version)) {
        read();
    }
}

void SvgPreview::setColor(const QString &property, const QColor &color)
{
    if (m_selected >= 0 && color.isValid()) {
        apply({svg::setProperty(m_text, m_source.elements.at(m_selected), property, color.name(QColor::HexRgb))});
    }
}

void SvgPreview::replaceColor(const QColor &from, const QColor &to)
{
    if (to.isValid()) {
        apply(svg::replaceColor(m_text, m_source, from, to.name(QColor::HexRgb)));
    }
}

void SvgPreview::toggleHidden(qint32 index)
{
    if (index < 0 || index >= m_source.elements.size()) {
        return;
    }
    if (!m_hidden.removeOne(index)) {
        m_hidden.emplace_back(index);
    }
    draw();
}

void SvgPreview::exportPng(const QUrl &file, qreal scale)
{
    if (!m_renderer.isValid()) {
        emit exported(tr("There is nothing to export."));
        return;
    }
    QImage image{(m_size * scale).toSize(), QImage::Format_ARGB32_Premultiplied};
    image.fill(Qt::transparent);
    {
        QPainter painter{&image};
        painter.setRenderHint(QPainter::Antialiasing);
        m_renderer.render(&painter, QRectF{QPointF{}, image.size()});
    }
    const auto bytes{images::encode(image, "png")};
    if (!bytes) {
        emit exported(bytes.error());
        return;
    }
    kode::sdk::Files::write(file, *bytes, this, [this](std::expected<void, QString> written) {
        emit exported(written ? QString{} : written.error());
    });
}
