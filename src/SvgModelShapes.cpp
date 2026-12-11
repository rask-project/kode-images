#include "SvgModel.h"

#include "SvgEdit.h"

#include <QPainterPathStroker>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace
{

// A new text's size and a new line's width, in the image.
constexpr qreal textSize{16};
constexpr qreal lineWidth{2};
// How near a double click must be to a segment to add a point there, in the image.
constexpr qreal segmentReach{8};

// The attributes a shape's look keeps when it becomes a path: all but its geometry and transform.
bool geometry(const QString &name)
{
    static const QStringList names{
        u"x"_s,
        u"y"_s,
        u"width"_s,
        u"height"_s,
        u"rx"_s,
        u"ry"_s,
        u"cx"_s,
        u"cy"_s,
        u"r"_s,
        u"x1"_s,
        u"y1"_s,
        u"x2"_s,
        u"y2"_s,
        u"d"_s,
        u"points"_s,
        u"transform"_s,
        u"id"_s,
        u"pathLength"_s,
    };
    return names.contains(name);
}

QString lookOf(const QString &text, const svg::Element &element)
{
    QString look;
    for (const svg::Attribute &attribute : element.attributes) {
        if (!geometry(attribute.name)) {
            look += text.sliced(attribute.at, attribute.end + 1 - attribute.at);
        }
    }
    return look;
}

bool scalesOnly(const QTransform &matrix)
{
    return qFuzzyIsNull(matrix.m12()) && qFuzzyIsNull(matrix.m21());
}

// The transform taken off, `names` set to `values`.
QList<svg::TextEdit>
withValues(const QString &text, const svg::Element &element, const QStringList &names, const QList<qreal> &values)
{
    QList<svg::TextEdit> edits{svg::setAttribute(text, element, u"transform"_s, {})};
    for (qsizetype i{0}; i < names.size(); ++i) {
        edits.append(svg::setAttribute(text, element, names.at(i), svg::number(values.at(i))));
    }
    return edits;
}

// A group's transform before each child's own.
QList<svg::TextEdit> intoChildren(const QString &text, const svg::Source &source, qint32 index)
{
    const svg::Element &group{source.elements.at(index)};
    const QString transform{svg::attributeValue(text, group, u"transform"_s)};
    QList<svg::TextEdit> edits{svg::setAttribute(text, group, u"transform"_s, {})};
    for (const qint32 child : svg::children(source, index)) {
        const svg::Element &element{source.elements.at(child)};
        const QString own{svg::attributeValue(text, element, u"transform"_s)};
        edits.append(
            svg::setAttribute(text, element, u"transform"_s, own.isEmpty() ? transform : transform + u' ' + own)
        );
    }
    return edits;
}

// A polyline's or polygon's points moved by `matrix`.
QList<svg::TextEdit> intoPoints(const QString &text, const svg::Element &element, const QTransform &matrix)
{
    const auto outline{svg::shapePath(text, element)};
    if (!outline) {
        return {};
    }
    const QPainterPath points{matrix.map(*outline)};
    const bool polygon{element.name == u"polygon"_s};
    QStringList written;
    for (qint32 i{0}; i < points.elementCount(); ++i) {
        const QPainterPath::Element point{points.elementAt(i)};
        // A polygon's closing line back to its start is not a point of its own.
        if (polygon && i > 0 && i == points.elementCount() - 1 && QPointF{point} == QPointF{points.elementAt(0)}) {
            continue;
        }
        written.emplace_back(u"%1,%2"_s.arg(svg::number(point.x), svg::number(point.y)));
    }
    QList<svg::TextEdit> edits{svg::setAttribute(text, element, u"transform"_s, {})};
    edits.append(svg::setAttribute(text, element, u"points"_s, written.join(u' ')));
    return edits;
}

// A rect's, circle's, ellipse's or line's attributes moved by a transform that only scales and moves them.
std::optional<QList<svg::TextEdit>> intoShape(const QString &text, const svg::Element &element, const QTransform &own)
{
    const auto value{[&](const QString &name) { return svg::lengthOf(svg::attributeValue(text, element, name)); }};
    const QString &name{element.name};
    if (name == u"line"_s) {
        const QPointF a{own.map(QPointF{value(u"x1"_s), value(u"y1"_s)})};
        const QPointF b{own.map(QPointF{value(u"x2"_s), value(u"y2"_s)})};
        return withValues(text, element, {u"x1"_s, u"y1"_s, u"x2"_s, u"y2"_s}, {a.x(), a.y(), b.x(), b.y()});
    }
    if (!scalesOnly(own)) {
        return std::nullopt;
    }
    const qreal sx{std::abs(own.m11())};
    const qreal sy{std::abs(own.m22())};
    if (name == u"rect"_s) {
        const QRectF area{own.mapRect(QRectF{value(u"x"_s), value(u"y"_s), value(u"width"_s), value(u"height"_s)})};
        return withValues(
            text,
            element,
            {u"x"_s, u"y"_s, u"width"_s, u"height"_s},
            {area.x(), area.y(), area.width(), area.height()}
        );
    }
    const QPointF center{own.map(QPointF{value(u"cx"_s), value(u"cy"_s)})};
    if (name == u"circle"_s && qFuzzyCompare(sx, sy)) {
        return withValues(text, element, {u"cx"_s, u"cy"_s, u"r"_s}, {center.x(), center.y(), value(u"r"_s) * sx});
    }
    if (name == u"ellipse"_s) {
        return withValues(
            text,
            element,
            {u"cx"_s, u"cy"_s, u"rx"_s, u"ry"_s},
            {center.x(), center.y(), value(u"rx"_s) * sx, value(u"ry"_s) * sy}
        );
    }
    return std::nullopt;
}

// The element's transform made into its geometry, when its kind allows.
std::optional<QList<svg::TextEdit>>
intoGeometry(const QString &text, const svg::Source &source, qint32 index, const QTransform &own)
{
    const svg::Element &element{source.elements.at(index)};
    if (element.name == u"g"_s) {
        return intoChildren(text, source, index);
    }
    if (element.name == u"path"_s) {
        QList<svg::TextEdit> edits{svg::setAttribute(text, element, u"transform"_s, {})};
        const svg::Path path{svg::transformed(svg::parsePath(svg::attributeValue(text, element, u"d"_s)), own)};
        edits.append(svg::setAttribute(text, element, u"d"_s, svg::pathText(path)));
        return edits;
    }
    if (element.name == u"polyline"_s || element.name == u"polygon"_s) {
        return intoPoints(text, element, own);
    }
    return intoShape(text, element, own);
}

} // namespace

std::optional<QPainterPath> SvgModel::outlineInImage(qint32 index) const
{
    const svg::Element *const chosen{element(index)};
    if (chosen == nullptr) {
        return std::nullopt;
    }
    const auto outline{svg::shapePath(m_text, *chosen)};
    if (!outline) {
        return std::nullopt;
    }
    return ownToImage(index).map(*outline);
}

void SvgModel::replaceWithPath(
    qint32 index,
    const QPainterPath &path,
    const QString &look,
    const QList<qint32> &removed
)
{
    const svg::Element &element{m_source.elements.at(index)};
    const QPainterPath inParent{parentToImage(index).inverted().map(path)};
    const QString written{u"<path%1 d=\"%2\"/>"_s.arg(look, svg::pathText(svg::pathOf(inParent)))};
    QList<svg::TextEdit> edits{svg::removeAll(m_text, m_source, removed)};
    const qint64 start{svg::mapped(edits, element.start)};
    edits.emplace_back(
        svg::TextEdit{.position = element.start, .count = element.close - element.start, .text = written}
    );
    apply(edits, {start}, false);
}

void SvgModel::addShape(const QString &kind, QPointF from, QPointF to)
{
    // In the group chosen, or the chosen element's group, else the root.
    qint32 parent{selected()};
    if (parent >= 0 && m_source.elements.at(parent).name != u"g"_s) {
        parent = m_source.elements.at(parent).parent;
    }
    if (parent >= 0 && m_source.elements.at(parent).name != u"g"_s) {
        parent = -1;
    }
    const QTransform back{(parent >= 0 ? ownToImage(parent) : parentToImage(-1)).inverted()};
    const QPointF a{back.map(from)};
    const QPointF b{back.map(to)};
    const qreal unit{QLineF{back.map(QPointF{}), back.map(QPointF{1, 0})}.length()};
    const QString fill{m_lastFill.isEmpty() ? u"#000000"_s : m_lastFill};
    const QRectF area{QRectF{a, b}.normalized()};
    QString written;
    if (kind == u"rect"_s) {
        written = u"<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" fill=\"%5\"/>"_s.arg(
            svg::number(area.x()),
            svg::number(area.y()),
            svg::number(area.width()),
            svg::number(area.height()),
            fill
        );
    } else if (kind == u"ellipse"_s) {
        const bool round{qFuzzyCompare(area.width(), area.height())};
        written = round ? u"<circle cx=\"%1\" cy=\"%2\" r=\"%3\" fill=\"%4\"/>"_s.arg(
                              svg::number(area.center().x()),
                              svg::number(area.center().y()),
                              svg::number(area.width() / 2),
                              fill
                          )
                        : u"<ellipse cx=\"%1\" cy=\"%2\" rx=\"%3\" ry=\"%4\" fill=\"%5\"/>"_s.arg(
                              svg::number(area.center().x()),
                              svg::number(area.center().y()),
                              svg::number(area.width() / 2),
                              svg::number(area.height() / 2),
                              fill
                          );
    } else if (kind == u"line"_s) {
        written = u"<line x1=\"%1\" y1=\"%2\" x2=\"%3\" y2=\"%4\" stroke=\"%5\" stroke-width=\"%6\"/>"_s.arg(
            svg::number(a.x()),
            svg::number(a.y()),
            svg::number(b.x()),
            svg::number(b.y()),
            fill,
            svg::number(lineWidth * unit)
        );
    } else {
        return;
    }
    applyChange(svg::insert(m_text, m_source, parent < 0 ? 0 : parent, written));
}

void SvgModel::addText(QPointF at)
{
    qint32 parent{selected()};
    if (parent >= 0 && m_source.elements.at(parent).name != u"g"_s) {
        parent = m_source.elements.at(parent).parent;
    }
    if (parent >= 0 && m_source.elements.at(parent).name != u"g"_s) {
        parent = -1;
    }
    const QTransform back{(parent >= 0 ? ownToImage(parent) : parentToImage(-1)).inverted()};
    const QPointF p{back.map(at)};
    const qreal unit{QLineF{back.map(QPointF{}), back.map(QPointF{1, 0})}.length()};
    const QString fill{m_lastFill.isEmpty() ? u"#000000"_s : m_lastFill};
    const QString written{
        u"<text x=\"%1\" y=\"%2\" font-size=\"%3\" fill=\"%4\">%5</text>"_s
            .arg(svg::number(p.x()), svg::number(p.y()), svg::number(textSize * unit), fill, tr("Text"))
    };
    applyChange(svg::insert(m_text, m_source, parent < 0 ? 0 : parent, written));
}

svg::Path SvgModel::editedPath() const
{
    return isPath() ? svg::parsePath(attribute(u"d"_s)) : svg::Path{};
}

void SvgModel::setEditingPath(bool editing)
{
    const bool wanted{editing && isPath()};
    if (m_editingPath == wanted) {
        return;
    }
    m_editingPath = wanted;
    m_pathNode = -1;
    emit pathChanged();
}

void SvgModel::setPathNode(qint32 node)
{
    if (m_pathNode != node) {
        m_pathNode = node;
        emit pathChanged();
    }
}

QVariantList SvgModel::pathNodes() const
{
    if (!m_editingPath) {
        return {};
    }
    const QTransform toImage{ownToImage(selected())};
    QVariantList nodes;
    for (const svg::PathNode &node : svg::nodes(editedPath())) {
        const QPointF p{toImage.map(node.point)};
        nodes.append(
            QVariantMap{
                {u"x"_s, p.x()},
                {u"y"_s, p.y()},
                {u"anchor"_s, node.anchor},
                {u"command"_s, node.command},
                {u"index"_s, node.index},
            }
        );
    }
    return nodes;
}

void SvgModel::movePathNode(qint32 node, QPointF to, bool finished)
{
    const svg::Path path{editedPath()};
    const QList<svg::PathNode> nodes{svg::nodes(path)};
    if (node < 0 || node >= nodes.size()) {
        return;
    }
    const QPointF local{ownToImage(selected()).inverted().map(to)};
    const svg::PathNode &moving{nodes.at(node)};
    const svg::Path moved{svg::moveNode(path, moving.command, moving.index, local)};
    const QList<svg::TextEdit> edits{
        svg::setAttribute(m_text, m_source.elements.at(selected()), u"d"_s, svg::pathText(moved))
    };
    if (finished) {
        m_live.clear();
        apply(edits);
        return;
    }
    m_live = edits;
    load();
    emit areasChanged();
}

void SvgModel::removePathNode()
{
    const svg::Path path{editedPath()};
    const QList<svg::PathNode> nodes{svg::nodes(path)};
    if (m_pathNode < 0 || m_pathNode >= nodes.size()) {
        return;
    }
    const svg::Path left{svg::removeNode(path, nodes.at(m_pathNode).command)};
    m_pathNode = -1;
    if (left.size() < 2) {
        removeSelected();
        return;
    }
    apply(svg::setAttribute(m_text, m_source.elements.at(selected()), u"d"_s, svg::pathText(left)));
}

void SvgModel::insertPathNode(QPointF at)
{
    const svg::Path path{editedPath()};
    const QTransform toImage{ownToImage(selected())};
    const svg::SegmentHit hit{svg::nearestSegment(path, toImage.inverted().map(at))};
    if (hit.command < 0) {
        return;
    }
    const qreal pixels{hit.distance * std::sqrt(std::abs(toImage.determinant()))};
    if (pixels > segmentReach) {
        return;
    }
    const svg::Path split{svg::splitSegment(path, hit.command, hit.t)};
    // The new anchor: the last point of the command now at hit.command.
    qint32 node{0};
    for (qint32 c{0}; c <= hit.command && c < split.size(); ++c) {
        node += static_cast<qint32>(split.at(c).points.size());
    }
    if (apply(svg::setAttribute(m_text, m_source.elements.at(selected()), u"d"_s, svg::pathText(split)))) {
        setPathNode(node - 1);
    }
}

void SvgModel::combine(const QString &how)
{
    QList<qint32> shapes;
    QList<QPainterPath> outlines;
    for (const qint32 index : chosen()) {
        if (auto outline{outlineInImage(index)}) {
            shapes.emplace_back(index);
            outlines.emplace_back(std::move(*outline));
        }
    }
    if (shapes.size() < 2) {
        return;
    }
    // The bottom one's place and look; the others cut from it, added or met.
    QPainterPath result{outlines.constFirst()};
    for (const QPainterPath &other : outlines.sliced(1)) {
        if (how == u"union"_s) {
            result = result.united(other);
        } else if (how == u"subtract"_s) {
            result = result.subtracted(other);
        } else if (how == u"intersect"_s) {
            result = result.intersected(other);
        } else if (how == u"exclude"_s) {
            result = result.united(other).subtracted(result.intersected(other));
        }
    }
    const qint32 bottom{shapes.constFirst()};
    const svg::Element &kept{m_source.elements.at(bottom)};
    const QString id{(kept.flags & svg::Element::OwnId) != 0U ? u" id=\"%1\""_s.arg(kept.id) : QString{}};
    replaceWithPath(bottom, result.simplified(), id + lookOf(m_text, kept), shapes.sliced(1));
}

void SvgModel::strokeToPath()
{
    const qint32 index{selected()};
    const svg::Element *const chosen{element(index)};
    if (chosen == nullptr || m_selection.size() != 1) {
        return;
    }
    const auto outline{svg::shapePath(m_text, *chosen)};
    const QString strokeColor{svg::declared(m_text, *chosen, u"stroke"_s)};
    if (!outline || strokeColor.isEmpty() || strokeColor == u"none"_s) {
        emit failed(tr("Only a shape with a stroke of its own can become a path."));
        return;
    }
    QPainterPathStroker stroker;
    const QString width{svg::declared(m_text, *chosen, u"stroke-width"_s)};
    stroker.setWidth(width.isEmpty() ? 1 : svg::lengthOf(width));
    const QString cap{svg::declared(m_text, *chosen, u"stroke-linecap"_s)};
    stroker.setCapStyle(cap == u"round"_s ? Qt::RoundCap : cap == u"square"_s ? Qt::SquareCap : Qt::FlatCap);
    const QString join{svg::declared(m_text, *chosen, u"stroke-linejoin"_s)};
    stroker.setJoinStyle(join == u"round"_s ? Qt::RoundJoin : join == u"bevel"_s ? Qt::BevelJoin : Qt::MiterJoin);
    const QPainterPath stroke{stroker.createStroke(*outline).simplified()};
    const QString transform{svg::attributeValue(m_text, *chosen, u"transform"_s)};
    const QString written{u"<path d=\"%1\" fill=\"%2\"%3/>"_s.arg(
        svg::pathText(svg::pathOf(stroke)),
        strokeColor,
        transform.isEmpty() ? QString{} : u" transform=\"%1\""_s.arg(transform)
    )};
    const QString fillColor{svg::declared(m_text, *chosen, u"fill"_s)};
    if (fillColor == u"none"_s) {
        // Nothing left of it but its stroke: the path in its place.
        apply(
            {{.position = chosen->start, .count = chosen->close - chosen->start, .text = written}},
            {chosen->start},
            false
        );
        return;
    }
    // Its fill stays, without the stroke; the stroke's path above it.
    const svg::Change after{svg::insertAfter(m_text, m_source, index, written)};
    const QList<svg::TextEdit> unstroked{svg::setProperty(m_text, *chosen, u"stroke"_s, u"none"_s)};
    QList<svg::TextEdit> edits{unstroked};
    edits.append(after.edits);
    apply(edits, {svg::mapped(unstroked, after.chosen.constFirst())}, false);
}

void SvgModel::convertToPath()
{
    const svg::Element *const chosen{element(selected())};
    if (chosen == nullptr || chosen->name == u"path"_s) {
        return;
    }
    const auto outline{svg::shapePath(m_text, *chosen)};
    if (!outline) {
        emit failed(tr("Only shapes (rect, circle, ellipse, line, polyline, polygon) can become paths."));
        return;
    }
    const QString transform{svg::attributeValue(m_text, *chosen, u"transform"_s)};
    const QString id{(chosen->flags & svg::Element::OwnId) != 0U ? u" id=\"%1\""_s.arg(chosen->id) : QString{}};
    const QString written{u"<path%1 d=\"%2\"%3%4/>"_s.arg(
        id,
        svg::pathText(svg::pathOf(*outline)),
        lookOf(m_text, *chosen),
        transform.isEmpty() ? QString{} : u" transform=\"%1\""_s.arg(transform)
    )};
    apply(
        {{.position = chosen->start, .count = chosen->close - chosen->start, .text = written}},
        {chosen->start},
        false
    );
}

void SvgModel::applyTransform()
{
    const qint32 index{selected()};
    const svg::Element *const chosen{element(index)};
    if (chosen == nullptr) {
        return;
    }
    const QTransform own{svg::transformOf(svg::attributeValue(m_text, *chosen, u"transform"_s))};
    if (own.isIdentity()) {
        return;
    }
    if (auto edits{intoGeometry(m_text, m_source, index, own)}) {
        apply(*edits);
        return;
    }
    const auto outline{svg::shapePath(m_text, *chosen)};
    if (!outline) {
        emit failed(tr("The transform of a %1 cannot be made into its geometry.").arg(chosen->name));
        return;
    }
    // Anything else (a turned rect or circle) becomes a path drawn where it shows.
    const QString id{(chosen->flags & svg::Element::OwnId) != 0U ? u" id=\"%1\""_s.arg(chosen->id) : QString{}};
    const QString written{
        u"<path%1 d=\"%2\"%3/>"_s.arg(id, svg::pathText(svg::pathOf(own.map(*outline))), lookOf(m_text, *chosen))
    };
    apply(
        {{.position = chosen->start, .count = chosen->close - chosen->start, .text = written}},
        {chosen->start},
        false
    );
}
