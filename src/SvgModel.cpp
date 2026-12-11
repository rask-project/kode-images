#include "SvgModel.h"

#include "SvgEdit.h"

#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace
{

// Read again this long after the last edit.
constexpr qint32 readDelay{120};
// The element chosen, as a band in the source (ARGB): Kode's selection blue, faint.
const QString bandColor{u"#2a0a84ff"_s};

// What Qt's SVG reader logs while a text is read, kept (its category's messages only).
QStringList &heard()
{
    static QStringList messages;
    return messages;
}

QtMessageHandler &previousHandler()
{
    static QtMessageHandler handler{nullptr};
    return handler;
}

void listen(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (context.category != nullptr && qstrcmp(context.category, "qt.svg") == 0) {
        if (!heard().contains(message)) {
            heard().emplace_back(message);
        }
        return;
    }
    if (previousHandler() != nullptr) {
        previousHandler()(type, context, message);
    }
}

// The attributes of a shape's geometry, by its name.
QStringList geometryOf(const QString &name)
{
    static const QHash<QString, QStringList> attributes{
        {u"rect"_s, {u"x"_s, u"y"_s, u"width"_s, u"height"_s, u"rx"_s, u"ry"_s}},
        {u"circle"_s, {u"cx"_s, u"cy"_s, u"r"_s}},
        {u"ellipse"_s, {u"cx"_s, u"cy"_s, u"rx"_s, u"ry"_s}},
        {u"line"_s, {u"x1"_s, u"y1"_s, u"x2"_s, u"y2"_s}},
        {u"polyline"_s, {u"points"_s}},
        {u"polygon"_s, {u"points"_s}},
        {u"path"_s, {u"d"_s}},
        {u"text"_s, {u"x"_s, u"y"_s}},
        {u"image"_s, {u"x"_s, u"y"_s, u"width"_s, u"height"_s}},
        {u"use"_s, {u"x"_s, u"y"_s}},
    };
    return attributes.value(name);
}

} // namespace

SvgModel::SvgModel(QObject *parent) : QObject{parent}
{
    m_reading.setSingleShot(true);
    m_reading.setInterval(readDelay);
    connect(&m_reading, &QTimer::timeout, this, &SvgModel::read);
    connect(&m_renderer, &QSvgRenderer::repaintNeeded, this, &SvgModel::drawingChanged);
}

SvgModel::~SvgModel()
{
    if (!m_document.isNull()) {
        m_document->setBands({});
    }
}

void SvgModel::setDocument(kode::sdk::DocumentRef *document)
{
    if (m_document == document) {
        return;
    }
    disconnect(m_changed);
    if (!m_document.isNull()) {
        m_document->setBands({});
    }
    m_document = document;
    if (document != nullptr) {
        m_changed = connect(document, &kode::sdk::DocumentRef::changed, &m_reading, qOverload<>(&QTimer::start));
    }
    emit documentChanged();
    m_selection.clear();
    m_hidden.clear();
    m_collapsed.clear();
    m_version = -1;
    read();
}

void SvgModel::setView(kode::sdk::ViewRef *view)
{
    if (m_view == view) {
        return;
    }
    m_view = view;
    emit viewChanged();
}

void SvgModel::read()
{
    m_reading.stop();
    if (!m_document.isNull() && m_document->version() == m_version && m_renderer.isValid()) {
        return;
    }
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
    const auto count{static_cast<qint32>(m_source.elements.size())};
    m_hidden.removeIf([count](qint32 index) { return index >= count; });
    m_collapsed.removeIf([count](qint32 index) { return index >= count; });
    m_selection.removeIf([count](qint32 index) { return index >= count; });
    if (m_hovered >= count) {
        m_hovered = -1;
    }
    m_live.clear();
    heard().clear();
    previousHandler() = qInstallMessageHandler(listen);
    load();
    qInstallMessageHandler(previousHandler());
    m_warnings = heard();
    if (m_editingPath && !isPath()) {
        m_editingPath = false;
    }
    emit sourceChanged();
    emit selectionChanged();
    emit areasChanged();
    emit pathChanged();
}

void SvgModel::load()
{
    m_drawn = svg::drawn(m_text, m_source, m_hidden, m_live);
    m_renderer.load(m_drawn);
    m_size = m_renderer.isValid() ? QSizeF{m_renderer.defaultSize()} : QSizeF{};
    if (m_renderer.isValid() && m_size.isEmpty()) {
        m_size = m_renderer.viewBoxF().size();
    }
    emit drawingChanged();
}

void SvgModel::render(QPainter &painter, const QRectF &target)
{
    if (m_renderer.isValid()) {
        m_renderer.render(&painter, target);
    }
}

QVariantList SvgModel::layers() const
{
    QVariantList layers;
    // Inside a collapsed group until here.
    qint64 skipUntil{-1};
    const auto count{static_cast<qint32>(m_source.elements.size())};
    for (qint32 index{0}; index < count; ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (!element.selectable() || element.start < skipUntil) {
            continue;
        }
        const bool group{index + 1 < count && m_source.elements.at(index + 1).parent == index};
        const bool collapsed{group && m_collapsed.contains(index)};
        if (collapsed) {
            skipUntil = element.close;
        }
        layers.append(
            QVariantMap{
                {u"index"_s, index},
                {u"label"_s, element.label},
                {u"name"_s, element.name},
                {u"depth"_s, element.depth},
                {u"hidden"_s, m_hidden.contains(index)},
                {u"group"_s, group},
                {u"collapsed"_s, collapsed},
            }
        );
    }
    return layers;
}

QVariantList SvgModel::colors() const
{
    QVariantList colors;
    for (const QColor &color : svg::colors(m_text, m_source)) {
        colors.append(color);
    }
    return colors;
}

QString SvgModel::title() const
{
    for (const qint32 child : svg::children(m_source, 0)) {
        if (m_source.elements.at(child).name == u"title"_s) {
            return svg::contentOf(m_text, m_source, child).value_or(QString{});
        }
    }
    return {};
}

QString SvgModel::description() const
{
    for (const qint32 child : svg::children(m_source, 0)) {
        if (m_source.elements.at(child).name == u"desc"_s) {
            return svg::contentOf(m_text, m_source, child).value_or(QString{});
        }
    }
    return {};
}

const svg::Element *SvgModel::element(qint32 index) const
{
    return index >= 0 && index < m_source.elements.size() ? &m_source.elements.at(index) : nullptr;
}

QString SvgModel::attribute(const QString &name) const
{
    const svg::Element *const chosen{element(selected())};
    return chosen == nullptr ? QString{} : svg::attributeValue(m_text, *chosen, name);
}

QVariantList SvgModel::selection() const
{
    QVariantList list;
    for (const qint32 index : m_selection) {
        list.append(index);
    }
    return list;
}

void SvgModel::setSelection(const QVariantList &selection)
{
    QList<qint32> indices;
    for (const QVariant &value : selection) {
        const qint32 index{value.toInt()};
        if (element(index) != nullptr && !indices.contains(index)) {
            indices.emplace_back(index);
        }
    }
    if (indices == m_selection) {
        return;
    }
    m_selection = std::move(indices);
    m_pathNode = -1;
    // Its groups listed open in the layers.
    bool opened{false};
    for (const qint32 index : m_selection) {
        for (qint32 at{m_source.elements.at(index).parent}; at >= 0; at = m_source.elements.at(at).parent) {
            opened = m_collapsed.removeOne(at) || opened;
        }
    }
    if (opened) {
        emit sourceChanged();
    }
    if (m_editingPath && !isPath()) {
        m_editingPath = false;
    }
    showSelection();
    emit selectionChanged();
    emit areasChanged();
    emit pathChanged();
}

void SvgModel::setSelected(qint32 selected)
{
    setSelection(selected < 0 ? QVariantList{} : QVariantList{selected});
}

void SvgModel::showSelection()
{
    if (m_document.isNull() || m_following) {
        return;
    }
    const svg::Element *const chosen{element(selected())};
    if (chosen == nullptr) {
        m_document->setBands({});
        return;
    }
    const qint64 first{m_document->lineAt(chosen->start)};
    const qint64 last{m_document->lineAt(std::max(chosen->start, chosen->close - 1))};
    m_document->setBands({{.line = first, .count = last - first + 1, .color = bandColor}});
    if (!m_view.isNull() && m_view->document() == m_document) {
        m_view->select(chosen->start, chosen->end);
    }
}

void SvgModel::followSource()
{
    if (m_view.isNull() || m_view->document() != m_document) {
        return;
    }
    const qint32 index{svg::elementHolding(m_source, m_view->cursorPosition())};
    m_following = true;
    setSelected(index);
    m_following = false;
    showSelection();
}

QVariantList SvgModel::selectionAreas() const
{
    QVariantList areas;
    for (const qint32 index : m_selection) {
        areas.append(areaOf(index));
    }
    return areas;
}

QRectF SvgModel::selectionBounds() const
{
    QRectF bounds;
    for (const qint32 index : m_selection) {
        bounds = bounds.isNull() ? areaOf(index) : bounds.united(areaOf(index));
    }
    return bounds;
}

QString SvgModel::selectedName() const
{
    if (m_selection.size() > 1) {
        return tr("%n elements", nullptr, static_cast<qint32>(m_selection.size()));
    }
    const svg::Element *const chosen{element(selected())};
    if (chosen == nullptr) {
        return {};
    }
    return chosen->label == chosen->name ? chosen->name : u"%1 · %2"_s.arg(chosen->name, chosen->label);
}

QString SvgModel::selectedTag() const
{
    const svg::Element *const chosen{element(selected())};
    return chosen == nullptr ? QString{} : chosen->name;
}

QString SvgModel::selectedId() const
{
    const svg::Element *const chosen{element(selected())};
    return chosen == nullptr || (chosen->flags & svg::Element::OwnId) == 0U ? QString{} : chosen->id;
}

QString SvgModel::selectedLabel() const
{
    return attribute(u"inkscape:label"_s);
}

QVariantList SvgModel::selectedAttributes() const
{
    const svg::Element *const chosen{element(selected())};
    if (chosen == nullptr) {
        return {};
    }
    QVariantList attributes;
    for (const QString &name : geometryOf(chosen->name)) {
        attributes.append(QVariantMap{{u"name"_s, name}, {u"value"_s, svg::attributeValue(m_text, *chosen, name)}});
    }
    return attributes;
}

bool SvgModel::hasContent() const
{
    const svg::Element *const chosen{element(selected())};
    return chosen != nullptr && (chosen->name == u"text"_s || chosen->name == u"tspan"_s) &&
           svg::linesOf(m_text, m_source, selected()).has_value();
}

QString SvgModel::selectedContent() const
{
    return hasContent() ? svg::linesOf(m_text, m_source, selected()).value_or(QString{}) : QString{};
}

QString SvgModel::value(const QString &property) const
{
    const svg::Element *const chosen{element(selected())};
    return chosen == nullptr ? QString{} : svg::declared(m_text, *chosen, property);
}

QVariantMap SvgModel::origin(const QString &property) const
{
    if (element(selected()) == nullptr || !value(property).isEmpty()) {
        return {{u"index"_s, svg::Origin::None}};
    }
    const qint32 from{svg::inheritedFrom(m_text, m_source, selected(), property)};
    const svg::Element *const ancestor{element(from)};
    return {{u"index"_s, from}, {u"label"_s, ancestor == nullptr ? QString{} : ancestor->label}};
}

QVariantList SvgModel::gradientStops() const
{
    qint32 gradient{svg::referenced(m_source, fill())};
    if (gradient < 0) {
        gradient = svg::referenced(m_source, stroke());
    }
    QVariantList stops;
    if (gradient < 0) {
        return stops;
    }
    for (const qint32 stop : svg::stopsOf(m_text, m_source, gradient)) {
        const svg::Element &element{m_source.elements.at(stop)};
        stops.append(
            QVariantMap{
                {u"index"_s, stop},
                {u"offset"_s, svg::attributeValue(m_text, element, u"offset"_s)},
                {u"color"_s, QColor::fromString(svg::declared(m_text, element, u"stop-color"_s))},
                {u"opacity"_s, svg::declared(m_text, element, u"stop-opacity"_s)},
            }
        );
    }
    return stops;
}

bool SvgModel::canGroup() const
{
    return !m_selection.isEmpty() && m_selection.constFirst() > 0;
}

bool SvgModel::canUngroup() const
{
    return selectedTag() == u"g"_s;
}

bool SvgModel::canCombine() const
{
    return std::ranges::count_if(chosen(), [this](qint32 index) {
               return svg::shapePath(m_text, m_source.elements.at(index)).has_value();
           }) >= 2;
}

bool SvgModel::isPath() const
{
    return selectedTag() == u"path"_s && m_selection.size() == 1;
}

void SvgModel::setHovered(qint32 hovered)
{
    if (m_hovered == hovered) {
        return;
    }
    m_hovered = hovered;
    emit hoveredChanged();
}

QRectF SvgModel::areaOf(qint32 index) const
{
    const svg::Element *const chosen{element(index)};
    if (chosen == nullptr || !m_renderer.isValid() || m_size.isEmpty() || !m_renderer.elementExists(chosen->id)) {
        return {};
    }
    const QRectF inBox{m_renderer.transformForElement(chosen->id).mapRect(m_renderer.boundsOnElement(chosen->id))};
    const QRectF box{m_renderer.viewBoxF()};
    const qreal sx{m_size.width() / box.width()};
    const qreal sy{m_size.height() / box.height()};
    return {(inBox.x() - box.x()) * sx, (inBox.y() - box.y()) * sy, inBox.width() * sx, inBox.height() * sy};
}

QPointF SvgModel::inViewBox(QPointF point) const
{
    const QRectF box{m_renderer.viewBoxF()};
    return {
        box.x() + (point.x() * box.width() / m_size.width()),
        box.y() + (point.y() * box.height() / m_size.height())
    };
}

QPointF SvgModel::toUnits(QPointF point) const
{
    return m_size.isEmpty() ? point : inViewBox(point);
}

QTransform SvgModel::parentToImage(qint32 index) const
{
    const QRectF box{m_renderer.viewBoxF()};
    const QTransform boxToImage{
        QTransform::fromTranslate(-box.x(), -box.y()) *
        QTransform::fromScale(m_size.width() / box.width(), m_size.height() / box.height())
    };
    const svg::Element *const chosen{element(index)};
    if (chosen == nullptr || !m_renderer.elementExists(chosen->id)) {
        return boxToImage;
    }
    return m_renderer.transformForElement(chosen->id) * boxToImage;
}

QTransform SvgModel::ownToImage(qint32 index) const
{
    const svg::Element *const chosen{element(index)};
    const QTransform own{
        chosen == nullptr ? QTransform{} : svg::transformOf(svg::attributeValue(m_text, *chosen, u"transform"_s))
    };
    return own * parentToImage(index);
}

QList<qint32> SvgModel::chosen() const
{
    return svg::outermost(m_source, m_selection);
}

qint32 SvgModel::elementAt(QPointF point)
{
    if (!m_renderer.isValid() || m_size.isEmpty()) {
        return -1;
    }
    return svg::elementAt(m_renderer, m_source, inViewBox(point), m_size.width() / m_renderer.viewBoxF().width());
}

qint32 SvgModel::elementBelow(QPointF point)
{
    if (!m_renderer.isValid() || m_size.isEmpty()) {
        return -1;
    }
    const QList<qint32> under{
        svg::elementsAt(m_renderer, m_source, inViewBox(point), m_size.width() / m_renderer.viewBoxF().width())
    };
    if (under.isEmpty()) {
        return -1;
    }
    const qsizetype at{under.indexOf(selected())};
    return at < 0 ? under.constFirst() : under.at((at + 1) % under.size());
}

void SvgModel::choose(qint32 index, bool toggle)
{
    if (!toggle) {
        setSelected(index);
        return;
    }
    if (index < 0) {
        return;
    }
    QVariantList next(selection());
    if (!next.removeOne(index)) {
        next.append(index);
    }
    setSelection(next);
}

void SvgModel::chooseIn(QRectF area, bool add)
{
    QVariantList next(add ? selection() : QVariantList{});
    const QRectF normalized{area.normalized()};
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (!element.selectable() || element.name == u"g"_s || m_hidden.contains(index) || next.contains(index)) {
            continue;
        }
        if (areaOf(index).intersects(normalized)) {
            next.append(index);
        }
    }
    setSelection(next);
}

void SvgModel::chooseNext(qint32 step)
{
    QList<qint32> shapes;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        if (m_source.elements.at(index).selectable() && m_source.elements.at(index).name != u"g"_s) {
            shapes.emplace_back(index);
        }
    }
    if (shapes.isEmpty()) {
        return;
    }
    const auto at{static_cast<qint32>(shapes.indexOf(selected()))};
    const auto count{static_cast<qint32>(shapes.size())};
    const qint32 next{at < 0 ? (step > 0 ? 0 : count - 1) : (((at + step) % count) + count) % count};
    setSelected(shapes.at(next));
}

void SvgModel::chooseAll()
{
    QVariantList all;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (element.selectable() && element.depth == 1) {
            all.append(index);
        }
    }
    setSelection(all);
}

void SvgModel::selectParent()
{
    if (selected() < 0) {
        return;
    }
    qint32 parent{m_source.elements.at(selected()).parent};
    while (parent >= 0 && !m_source.elements.at(parent).selectable()) {
        parent = m_source.elements.at(parent).parent;
    }
    setSelected(parent);
}

void SvgModel::chooseSame(const QString &property)
{
    const QColor wanted{QColor::fromString(value(property))};
    if (!wanted.isValid()) {
        return;
    }
    QVariantList same;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (element.selectable() && element.name != u"g"_s &&
            QColor::fromString(svg::declared(m_text, element, property)) == wanted) {
            same.append(index);
        }
    }
    setSelection(same);
}

bool SvgModel::apply(const QList<svg::TextEdit> &edits, const QList<qint64> &chosen, bool keepSelection)
{
    return !edits.isEmpty() && applyText(svg::applied(m_text, edits), chosen, keepSelection);
}

bool SvgModel::applyText(const QString &text, const QList<qint64> &chosen, bool keepSelection)
{
    if (m_document.isNull() || text == m_text) {
        return false;
    }
    const svg::TextEdit edit{svg::difference(m_text, text)};
    QList<qint64> starts{chosen};
    if (keepSelection && chosen.isEmpty()) {
        for (const qint32 index : m_selection) {
            starts.emplace_back(svg::mapped({edit}, m_source.elements.at(index).start));
        }
    }
    if (!m_document->applyEdits(
            {kode::sdk::Edit{.position = edit.position, .count = edit.count, .text = edit.text}},
            m_version
        )) {
        return false;
    }
    m_selection.clear();
    m_live.clear();
    read();
    QVariantList next;
    for (const qint64 start : starts) {
        if (const qint32 index{svg::elementStartingAt(m_source, start)}; index >= 0) {
            next.append(index);
        }
    }
    m_selection.clear();
    setSelection(next);
    // Shown again even when the indices are the same: the source moved.
    showSelection();
    emit selectionChanged();
    emit areasChanged();
    return true;
}

void SvgModel::setColor(const QString &property, const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    QList<svg::TextEdit> edits;
    for (const qint32 index : m_selection) {
        edits.emplace_back(svg::setProperty(m_text, m_source.elements.at(index), property, color.name(QColor::HexRgb)));
    }
    if (property == u"fill"_s) {
        m_lastFill = color.name(QColor::HexRgb);
    }
    apply(edits);
}

void SvgModel::setValue(const QString &property, const QString &value)
{
    QList<svg::TextEdit> edits;
    for (const qint32 index : m_selection) {
        const svg::Element &element{m_source.elements.at(index)};
        if (value.trimmed().isEmpty()) {
            edits.append(svg::clearProperty(m_text, element, property));
        } else {
            edits.emplace_back(svg::setProperty(m_text, element, property, svg::escaped(value.trimmed())));
        }
    }
    apply(edits);
}

void SvgModel::replaceColor(const QColor &from, const QColor &to)
{
    if (to.isValid()) {
        apply(svg::replaceColor(m_text, m_source, from, to.name(QColor::HexRgb)));
    }
}

void SvgModel::setAttributeValue(const QString &name, const QString &value)
{
    if (const svg::Element *const chosen{element(selected())}) {
        apply(svg::setAttribute(m_text, *chosen, name, value.trimmed()));
    }
}

void SvgModel::renameId(const QString &id)
{
    static const QRegularExpression valid{u"^[A-Za-z_][\\w.-]*$"_s};
    const QString wanted{id.trimmed()};
    if (selected() < 0 || wanted == selectedId()) {
        return;
    }
    if (!wanted.isEmpty() && (!valid.match(wanted).hasMatch() || svg::idsOf(m_source).contains(wanted))) {
        emit failed(tr("“%1” cannot be the id: it is taken or not a name.").arg(wanted));
        emit selectionChanged();
        return;
    }
    apply(svg::renameId(m_text, m_source, selected(), wanted));
}

void SvgModel::setLabel(const QString &label)
{
    const svg::Element *const chosen{element(selected())};
    if (chosen == nullptr) {
        return;
    }
    QList<svg::TextEdit> edits{svg::setAttribute(m_text, *chosen, u"inkscape:label"_s, label.trimmed())};
    // The prefix declared where it is first used.
    if (!label.trimmed().isEmpty() && !m_text.contains(u"xmlns:inkscape"_s)) {
        edits.append(
            svg::setAttribute(
                m_text,
                m_source.elements.constFirst(),
                u"xmlns:inkscape"_s,
                u"http://www.inkscape.org/namespaces/inkscape"_s
            )
        );
    }
    apply(edits);
}

void SvgModel::setContent(const QString &content)
{
    if (const svg::Element *const chosen{element(selected())}; chosen != nullptr && hasContent()) {
        apply(
            chosen->name == u"text"_s ? svg::setLines(m_text, *chosen, content)
                                      : svg::setContent(m_text, *chosen, QString{content}.replace(u'\n', u' '))
        );
    }
}

void SvgModel::setStop(qint32 stop, const QString &offset, const QColor &color, const QString &opacity)
{
    const svg::Element *const chosen{element(stop)};
    if (chosen == nullptr || chosen->name != u"stop"_s) {
        return;
    }
    QList<svg::TextEdit> edits{svg::setAttribute(m_text, *chosen, u"offset"_s, offset.trimmed())};
    if (color.isValid()) {
        edits.emplace_back(svg::setProperty(m_text, *chosen, u"stop-color"_s, color.name(QColor::HexRgb)));
    }
    if (opacity.trimmed().isEmpty()) {
        edits.append(svg::clearProperty(m_text, *chosen, u"stop-opacity"_s));
    } else {
        edits.emplace_back(svg::setProperty(m_text, *chosen, u"stop-opacity"_s, opacity.trimmed()));
    }
    apply(edits);
}

void SvgModel::addStop()
{
    const QVariantList stops(gradientStops());
    if (stops.isEmpty()) {
        return;
    }
    const qint32 last{stops.constLast().toMap().value(u"index"_s).toInt()};
    const svg::Element &lastStop{m_source.elements.at(last)};
    const QColor color{stops.constLast().toMap().value(u"color"_s).value<QColor>()};
    const svg::Change change{svg::insert(
        m_text,
        m_source,
        lastStop.parent,
        u"<stop offset=\"1\" stop-color=\"%1\"/>"_s.arg(color.name(QColor::HexRgb))
    )};
    apply(change.edits);
}

void SvgModel::removeStop(qint32 stop)
{
    const svg::Element *const chosen{element(stop)};
    if (chosen != nullptr && chosen->name == u"stop"_s && gradientStops().size() > 1) {
        apply({svg::remove(m_text, *chosen)});
    }
}

void SvgModel::setTitle(const QString &title)
{
    for (const qint32 child : svg::children(m_source, 0)) {
        const svg::Element &element{m_source.elements.at(child)};
        if (element.name == u"title"_s) {
            apply(
                title.isEmpty() ? QList<svg::TextEdit>{svg::remove(m_text, element)}
                                : svg::setContent(m_text, element, title)
            );
            return;
        }
    }
    if (title.isEmpty() || m_source.elements.isEmpty()) {
        return;
    }
    const svg::Element &root{m_source.elements.constFirst()};
    QString escapedTitle{title};
    escapedTitle.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s);
    apply(
        {{.position = root.end,
          .count = 0,
          .text = u"\n%1<title>%2</title>"_s.arg(svg::indentUnit(m_text, m_source), escapedTitle)}}
    );
}

void SvgModel::setDescription(const QString &description)
{
    for (const qint32 child : svg::children(m_source, 0)) {
        const svg::Element &element{m_source.elements.at(child)};
        if (element.name == u"desc"_s) {
            apply(
                description.isEmpty() ? QList<svg::TextEdit>{svg::remove(m_text, element)}
                                      : svg::setContent(m_text, element, description)
            );
            return;
        }
    }
    if (description.isEmpty() || m_source.elements.isEmpty()) {
        return;
    }
    // After the title when there is one.
    qint64 position{m_source.elements.constFirst().end};
    for (const qint32 child : svg::children(m_source, 0)) {
        if (m_source.elements.at(child).name == u"title"_s) {
            position = m_source.elements.at(child).close;
        }
    }
    QString escapedDescription{description};
    escapedDescription.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s);
    apply(
        {{.position = position,
          .count = 0,
          .text = u"\n%1<desc>%2</desc>"_s.arg(svg::indentUnit(m_text, m_source), escapedDescription)}}
    );
}

void SvgModel::toggleCollapsed(qint32 index)
{
    if (element(index) == nullptr) {
        return;
    }
    if (!m_collapsed.removeOne(index)) {
        m_collapsed.emplace_back(index);
    }
    emit sourceChanged();
}

void SvgModel::toggleHidden(qint32 index)
{
    if (element(index) == nullptr) {
        return;
    }
    if (!m_hidden.removeOne(index)) {
        m_hidden.emplace_back(index);
    }
    load();
    emit sourceChanged();
    emit areasChanged();
}
