#include "SvgPreview.h"

#include "ImageOps.h"

#include <Kode/Sdk/Files.h>

#include <QPainter>


namespace
{

// Read again this long after the last edit.
constexpr qint32 readDelay{120};

} // namespace

SvgPreview::SvgPreview(QQuickItem *parent) : QQuickPaintedItem{parent}
{
    m_reading.setSingleShot(true);
    m_reading.setInterval(readDelay);
    connect(&m_reading, &QTimer::timeout, this, &SvgPreview::read);
    connect(&m_renderer, &QSvgRenderer::repaintNeeded, this, [this] { update(); });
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
    update();
}

void SvgPreview::setOrigin(QPointF origin)
{
    if (m_origin == origin) {
        return;
    }
    m_origin = origin;
    emit originChanged();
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
    update();
}

void SvgPreview::paint(QPainter *painter)
{
    if (!m_renderer.isValid()) {
        return;
    }
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(m_origin);
    painter->scale(m_zoom, m_zoom);
    m_renderer.render(painter, QRectF{QPointF{}, m_size});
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
