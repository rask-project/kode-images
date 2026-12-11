#include "SvgSource.h"

#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QXmlStreamReader>

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <ranges>

using namespace Qt::StringLiterals;

namespace svg
{

namespace
{

// What draws: the rest (definitions, metadata) only when used.
bool drawable(QStringView name)
{
    static const QStringList names{
        u"path"_s,
        u"rect"_s,
        u"circle"_s,
        u"ellipse"_s,
        u"line"_s,
        u"polyline"_s,
        u"polygon"_s,
        u"text"_s,
        u"use"_s,
        u"image"_s,
        u"g"_s,
    };
    return names.contains(name);
}

bool unrendered(QStringView name)
{
    static const QStringList names{
        u"defs"_s,
        u"clipPath"_s,
        u"mask"_s,
        u"symbol"_s,
        u"pattern"_s,
        u"marker"_s,
        u"linearGradient"_s,
        u"radialGradient"_s,
        u"filter"_s,
        u"style"_s,
        u"metadata"_s,
        u"title"_s,
        u"desc"_s,
    };
    return names.contains(name);
}

// The attributes of the start tag at [start, end), from after its name.
QList<Attribute> attributesIn(const QString &text, qint64 from, qint64 end)
{
    static const QRegularExpression attribute{
        uR"(\s([^\s=/>]+)\s*=\s*(["'])(.*?)\2)"_s,
        QRegularExpression::DotMatchesEverythingOption
    };
    QList<Attribute> attributes;
    const QString tag{text.sliced(from, end - from)};
    for (auto matches{attribute.globalMatch(tag)}; matches.hasNext();) {
        const auto match{matches.next()};
        attributes.emplace_back(
            Attribute{
                .name = match.captured(1),
                .at = from + match.capturedStart(),
                .start = from + match.capturedStart(3),
                .end = from + match.capturedEnd(3),
            }
        );
    }
    return attributes;
}

// `property`'s value in the declarations at [start, end) (a style attribute's, a sheet's): [start, end) of it.
QList<std::pair<qint64, qint64>> declarations(const QString &text, qint64 start, qint64 end, const QString &property)
{
    const QRegularExpression declaration{
        u"(?:^|[;{\\s])%1\\s*:\\s*([^;}]*[^;}\\s])"_s.arg(QRegularExpression::escape(property))
    };
    QList<std::pair<qint64, qint64>> found;
    const QString part{text.sliced(start, end - start)};
    for (auto matches{declaration.globalMatch(part)}; matches.hasNext();) {
        const auto match{matches.next()};
        found.emplace_back(start + match.capturedStart(1), start + match.capturedEnd(1));
    }
    return found;
}

// Where `element` declares `property`: in its style, else its attribute; {-1, -1}: nowhere.
std::pair<qint64, qint64> declaration(const QString &text, const Element &element, const QString &property)
{
    if (const Attribute *const style{element.attribute(u"style"_s)}) {
        if (const auto found{declarations(text, style->start, style->end, property)}; !found.isEmpty()) {
            return found.constLast();
        }
    }
    if (const Attribute *const attribute{element.attribute(property)}) {
        return {attribute->start, attribute->end};
    }
    return {-1, -1};
}

// Every color value in the text: [start, end) each.
QList<std::pair<qint64, qint64>> colorValues(const QString &text, const Source &source)
{
    QList<std::pair<qint64, qint64>> values;
    for (const Element &element : source.elements) {
        for (const QString &property : colorProperties()) {
            if (const Attribute *const attribute{element.attribute(property)}) {
                values.emplace_back(attribute->start, attribute->end);
            }
            if (const Attribute *const style{element.attribute(u"style"_s)}) {
                values.append(declarations(text, style->start, style->end, property));
            }
        }
    }
    for (const auto &[start, end] : source.sheets) {
        for (const QString &property : colorProperties()) {
            values.append(declarations(text, start, end, property));
        }
    }
    std::ranges::sort(values);
    return values;
}

// How far from a shape a click still takes it, in screen pixels.
constexpr qreal reach{3};

// Whether `element` drawn by `renderer` is at `point` of the view box, `scale` screen pixels a unit.
bool hits(QSvgRenderer &renderer, const Element &element, QPointF point, qreal scale)
{
    if (!renderer.elementExists(element.id)) {
        return false;
    }
    const QTransform parent{renderer.transformForElement(element.id)};
    const QPointF local{parent.inverted().map(point)};
    const QRectF bounds{renderer.boundsOnElement(element.id)};
    // Screen pixels a unit of the element's parent.
    const qreal localScale{scale * std::sqrt(std::abs(parent.determinant()))};
    const qreal margin{reach / localScale};
    if (!bounds.adjusted(-margin, -margin, margin, margin).contains(local)) {
        return false;
    }
    // Drawn alone around the point, as on screen: anything there is a hit.
    constexpr qint32 side{static_cast<qint32>((2 * reach) + 1)};
    QImage around{side, side, QImage::Format_ARGB32_Premultiplied};
    around.fill(Qt::transparent);
    {
        QPainter painter{&around};
        painter.translate(side / 2.0, side / 2.0);
        painter.scale(localScale, localScale);
        painter.translate(-local);
        renderer.render(&painter, element.id, bounds);
    }
    return std::ranges::any_of(std::views::iota(0, side * side), [&around](qint32 at) {
        return qAlpha(around.pixel(at % side, at / side)) > 0;
    });
}

// Where the line holding `position` starts (lastIndexOf() from -1 would search from the end).
qint64 lineStartOf(const QString &text, qint64 position)
{
    return position <= 0 ? 0 : text.lastIndexOf(u'\n', position - 1) + 1;
}

QColor colorAt(const QString &text, std::pair<qint64, qint64> value)
{
    return QColor::fromString(QStringView{text}.sliced(value.first, value.second - value.first).trimmed());
}

// Where parse() is in the text.
struct Reading {
    Source source;
    // The elements open, innermost last.
    QList<qint32> open;
    // Where the <style> open started its sheet; -1: none.
    qint64 styleStart{-1};
    // How deep the first element not drawn is; -1: none open.
    qint32 hiddenFrom{-1};
};

void ended(Reading &reading, const QXmlStreamReader &reader, const QString &text)
{
    if (reader.name() == u"style" && reading.styleStart >= 0) {
        const qint64 end{text.lastIndexOf(u'<', reader.characterOffset() - 1)};
        reading.source.sheets.emplace_back(reading.styleStart, std::max(reading.styleStart, end));
        reading.styleStart = -1;
    }
    if (!reading.open.isEmpty()) {
        reading.source.elements[reading.open.takeLast()].close = reader.characterOffset();
    }
    if (reading.open.size() <= reading.hiddenFrom) {
        reading.hiddenFrom = -1;
    }
}

void started(Reading &reading, const QXmlStreamReader &reader, const QString &text)
{
    const qint64 end{reader.characterOffset()};
    const qint64 start{text.lastIndexOf(u'<', end - 1)};
    const QString qualified{reader.qualifiedName().toString()};
    const auto depth{static_cast<qint32>(reading.open.size())};
    Element element{
        .name = reader.name().toString(),
        .id = reader.attributes().value(u"id"_s).toString(),
        .label = reader.attributes().value(u"http://www.inkscape.org/namespaces/inkscape"_s, u"label"_s).toString(),
        .attributes = attributesIn(text, start + 1 + qualified.size(), end),
        .start = start,
        .nameEnd = start + 1 + qualified.size(),
        .end = end,
        .close = end,
        .flags = 0U,
        .parent = reading.open.isEmpty() ? -1 : reading.open.constLast(),
        .depth = depth,
    };
    if (reading.hiddenFrom < 0 && unrendered(element.name)) {
        reading.hiddenFrom = depth;
    }
    if (element.name == u"style") {
        reading.styleStart = end;
    }
    if (!qualified.contains(u':') && reading.hiddenFrom < 0 && drawable(element.name)) {
        element.flags |= Element::Selectable;
    }
    if (!element.id.isEmpty()) {
        element.flags |= Element::OwnId;
    } else {
        element.id = u"kode-%1"_s.arg(reading.source.elements.size());
    }
    if (element.label.isEmpty()) {
        element.label = (element.flags & Element::OwnId) != 0U ? element.id : element.name;
    }
    reading.open.emplace_back(static_cast<qint32>(reading.source.elements.size()));
    reading.source.elements.emplace_back(std::move(element));
}

} // namespace

const Attribute *Element::attribute(const QString &name) const
{
    const auto found{std::ranges::find(attributes, name, &Attribute::name)};
    return found != attributes.end() ? &*found : nullptr;
}

const QStringList &colorProperties()
{
    static const QStringList properties{u"fill"_s, u"stroke"_s, u"stop-color"_s, u"color"_s, u"flood-color"_s};
    return properties;
}

std::expected<Source, QString> parse(const QString &text)
{
    Reading reading;
    QXmlStreamReader reader{text};
    while (!reader.atEnd()) {
        const auto token{reader.readNext()};
        if (token == QXmlStreamReader::EndElement) {
            ended(reading, reader, text);
        } else if (token == QXmlStreamReader::StartElement) {
            started(reading, reader, text);
        }
    }
    if (reader.hasError()) {
        return std::unexpected{QObject::tr("line %1: %2").arg(reader.lineNumber()).arg(reader.errorString())};
    }
    return std::move(reading.source);
}

QByteArray drawn(const QString &text, const Source &source, const QList<qint32> &hidden, const QList<TextEdit> &changes)
{
    QList<TextEdit> inserted{changes};
    for (qint32 index{0}; index < source.elements.size(); ++index) {
        const Element &element{source.elements.at(index)};
        if ((element.flags & Element::OwnId) == 0U) {
            inserted.emplace_back(
                TextEdit{.position = element.nameEnd, .count = 0, .text = u" id=\"%1\""_s.arg(element.id)}
            );
        }
        if (hidden.contains(index)) {
            inserted.emplace_back(setProperty(text, element, u"display"_s, u"none"_s));
        }
    }
    std::ranges::stable_sort(inserted, {}, &TextEdit::position);
    QString copy;
    copy.reserve(text.size() + (inserted.size() * 16));
    qint64 at{0};
    for (const TextEdit &edit : inserted) {
        copy.append(QStringView{text}.sliced(at, edit.position - at));
        copy.append(edit.text);
        at = edit.position + edit.count;
    }
    copy.append(QStringView{text}.sliced(at));
    return masked(copy).toUtf8();
}

QString masked(const QString &text)
{
    static const QRegularExpression clip{
        u"<clipPath\\b([^>]*?)(/?)>"_s,
    };
    static const QRegularExpression units{u"clipPathUnits\\s*=\\s*[\"']objectBoundingBox[\"']"_s};
    static const QRegularExpression paint{
        u"\\s(?:fill|stroke|fill-opacity|stroke-opacity|opacity)\\s*=\\s*(\"[^\"]*\"|'[^']*')"_s
    };
    static const QRegularExpression reference{u"clip-path(\\s*[:=]\\s*[\"']?\\s*url\\()"_s};
    if (!text.contains(u"clipPath"_s)) {
        return text;
    }
    QString out;
    out.reserve(text.size() + 256);
    qsizetype at{0};
    for (QRegularExpressionMatchIterator found{clip.globalMatch(text)}; found.hasNext();) {
        const QRegularExpressionMatch match{found.next()};
        if (match.capturedStart() < at) {
            continue;
        }
        out.append(QStringView{text}.sliced(at, match.capturedStart() - at));
        QString attributes{match.captured(1)};
        const bool boundingBox{attributes.contains(units)};
        attributes.remove(units);
        // White where the clip lets through, over the whole canvas.
        const QString open{
            u"<mask%1 maskUnits=\"userSpaceOnUse\" x=\"-100000\" y=\"-100000\" width=\"200000\" height=\"200000\"%2"_s
                .arg(attributes, boundingBox ? u" maskContentUnits=\"objectBoundingBox\""_s : QString{})
        };
        if (match.captured(2) == u"/"_s) {
            out.append(open + u"/>"_s);
            at = match.capturedEnd();
            continue;
        }
        const qsizetype close{text.indexOf(u"</clipPath>"_s, match.capturedEnd())};
        if (close < 0) {
            at = match.capturedStart();
            break;
        }
        QString shapes{text.sliced(match.capturedEnd(), close - match.capturedEnd())};
        shapes.remove(paint);
        out.append(open + u"><g fill=\"#fff\" stroke=\"none\">"_s + shapes + u"</g></mask>"_s);
        at = close + qsizetype{11};
    }
    out.append(QStringView{text}.sliced(at));
    return out.replace(reference, u"mask\\1"_s);
}

QString declared(const QString &text, const Element &element, const QString &property)
{
    const auto [start, end]{declaration(text, element, property)};
    return start < 0 ? QString{} : text.sliced(start, end - start).trimmed();
}

TextEdit setProperty(const QString &text, const Element &element, const QString &property, const QString &value)
{
    if (const auto [start, end]{declaration(text, element, property)}; start >= 0) {
        return {.position = start, .count = end - start, .text = value};
    }
    return {.position = element.nameEnd, .count = 0, .text = u" %1=\"%2\""_s.arg(property, value)};
}

TextEdit remove(const QString &text, const Element &element)
{
    const auto [from, to]{block(text, element)};
    return {.position = from, .count = to - from, .text = {}};
}

TextEdit translate(const QString &text, const Element &element, QPointF by)
{
    return transform(text, element, QTransform::fromTranslate(by.x(), by.y()));
}

QList<TextEdit> clearProperty(const QString &text, const Element &element, const QString &property)
{
    QList<TextEdit> edits;
    if (const Attribute *const style{element.attribute(u"style"_s)}) {
        const QRegularExpression declaration{u"(^|;)\\s*%1\\s*:[^;]*(;|$)"_s.arg(QRegularExpression::escape(property))};
        const QString value{text.sliced(style->start, style->end - style->start)};
        for (auto matches{declaration.globalMatch(value)}; matches.hasNext();) {
            const auto match{matches.next()};
            // The separator before it kept when one follows.
            const qint64 from{match.capturedStart() + match.capturedLength(1)};
            edits.emplace_back(
                TextEdit{.position = style->start + from, .count = match.capturedEnd() - from, .text = {}}
            );
        }
    }
    if (const Attribute *const attribute{element.attribute(property)}) {
        edits.emplace_back(
            TextEdit{.position = attribute->at, .count = attribute->end + 1 - attribute->at, .text = {}}
        );
    }
    return edits;
}

QString attributeValue(const QString &text, const Element &element, const QString &name)
{
    const Attribute *const attribute{element.attribute(name)};
    return attribute == nullptr ? QString{} : text.sliced(attribute->start, attribute->end - attribute->start);
}

QList<TextEdit> setAttribute(const QString &text, const Element &element, const QString &name, const QString &value)
{
    const Attribute *const attribute{element.attribute(name)};
    if (value.isEmpty()) {
        if (attribute == nullptr) {
            return {};
        }
        return {{.position = attribute->at, .count = attribute->end + 1 - attribute->at, .text = {}}};
    }
    if (attribute != nullptr) {
        if (text.sliced(attribute->start, attribute->end - attribute->start) == escaped(value)) {
            return {};
        }
        return {{.position = attribute->start, .count = attribute->end - attribute->start, .text = escaped(value)}};
    }
    return {{.position = element.nameEnd, .count = 0, .text = u" %1=\"%2\""_s.arg(name, escaped(value))}};
}

std::pair<qint64, qint64> block(const QString &text, const Element &element)
{
    const qint64 lineStart{lineStartOf(text, element.start)};
    qint64 lineEnd{text.indexOf(u'\n', element.close)};
    lineEnd = lineEnd < 0 ? text.size() : lineEnd + 1;
    const auto blank{[](QStringView part) { return part.trimmed().isEmpty(); }};
    if (blank(QStringView{text}.sliced(lineStart, element.start - lineStart)) &&
        blank(QStringView{text}.sliced(element.close, lineEnd - element.close))) {
        return {lineStart, lineEnd};
    }
    return {element.start, element.close};
}

QString indentOf(const QString &text, const Element &element)
{
    const qint64 lineStart{lineStartOf(text, element.start)};
    const QStringView before{QStringView{text}.sliced(lineStart, element.start - lineStart)};
    const auto spaces{std::ranges::find_if(before, [](QChar c) { return !c.isSpace(); })};
    return before.first(spaces - before.begin()).toString();
}

TextEdit transform(const QString &text, const Element &element, const QTransform &by)
{
    static const QRegularExpression leading{uR"(^\s*(translate|matrix)\s*\(([^)]*)\))"_s};
    const Attribute *const attribute{element.attribute(u"transform"_s)};
    if (attribute == nullptr) {
        return {.position = element.nameEnd, .count = 0, .text = u" transform=\"%1\""_s.arg(transformText(by))};
    }
    const QString value{text.sliced(attribute->start, attribute->end - attribute->start)};
    const auto match{leading.match(value)};
    if (match.hasMatch()) {
        const QTransform merged{transformOf(match.captured()) * by};
        return {
            .position = attribute->start + match.capturedStart(),
            .count = match.capturedLength(),
            .text = transformText(merged)
        };
    }
    return {.position = attribute->start, .count = 0, .text = transformText(by) + u' '};
}

QTransform transformOf(QStringView value)
{
    static const QRegularExpression item{uR"(([a-zA-Z]+)\s*\(([^)]*)\))"_s};
    static const QRegularExpression separator{uR"([\s,]+)"_s};
    QTransform total;
    for (auto matches{item.globalMatchView(value)}; matches.hasNext();) {
        const auto match{matches.next()};
        QList<qreal> n;
        for (const QString &part : match.captured(2).split(separator, Qt::SkipEmptyParts)) {
            n.emplace_back(part.toDouble());
        }
        const auto at{[&n](qsizetype i, qreal fallback) { return i < n.size() ? n.at(i) : fallback; }};
        const QString name{match.captured(1)};
        QTransform one;
        if (name == u"translate"_s) {
            one = QTransform::fromTranslate(at(0, 0), at(1, 0));
        } else if (name == u"scale"_s) {
            one = QTransform::fromScale(at(0, 1), at(1, at(0, 1)));
        } else if (name == u"rotate"_s) {
            const QPointF center{at(1, 0), at(2, 0)};
            one = QTransform::fromTranslate(-center.x(), -center.y()) * QTransform{}.rotate(at(0, 0)) *
                  QTransform::fromTranslate(center.x(), center.y());
        } else if (name == u"skewX"_s) {
            one = QTransform{1, 0, std::tan(qDegreesToRadians(at(0, 0))), 1, 0, 0};
        } else if (name == u"skewY"_s) {
            one = QTransform{1, std::tan(qDegreesToRadians(at(0, 0))), 0, 1, 0, 0};
        } else if (name == u"matrix"_s) {
            one = QTransform{at(0, 1), at(1, 0), at(2, 0), at(3, 1), at(4, 0), at(5, 0)};
        }
        // Listed first, applied last.
        total = one * total;
    }
    return total;
}

QString transformText(const QTransform &matrix)
{
    if (matrix.type() <= QTransform::TxTranslate) {
        return u"translate(%1 %2)"_s.arg(number(matrix.dx()), number(matrix.dy()));
    }
    if (matrix.type() == QTransform::TxScale && qFuzzyIsNull(matrix.dx()) && qFuzzyIsNull(matrix.dy())) {
        return u"scale(%1 %2)"_s.arg(number(matrix.m11(), 6), number(matrix.m22(), 6));
    }
    return u"matrix(%1 %2 %3 %4 %5 %6)"_s.arg(
        number(matrix.m11(), 6),
        number(matrix.m12(), 6),
        number(matrix.m21(), 6),
        number(matrix.m22(), 6),
        number(matrix.dx()),
        number(matrix.dy())
    );
}

QString number(qreal value, qint32 decimals)
{
    const qreal scale{std::pow(10.0, decimals)};
    const qreal rounded{std::round(value * scale) / scale};
    // No "-0".
    return QString::number(qFuzzyIsNull(rounded) ? 0.0 : rounded, 'g', 15);
}

QString escaped(QString value)
{
    return value.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s).replace(u'"', u"&quot;"_s);
}

QString applied(QString text, QList<TextEdit> edits)
{
    // Back to front; at one position the last listed first, so they end up in their order.
    QList<qsizetype> order(edits.size());
    std::ranges::iota(order, 0);
    std::ranges::sort(order, [&edits](qsizetype a, qsizetype b) {
        const qint64 pa{edits.at(a).position};
        const qint64 pb{edits.at(b).position};
        return pa != pb ? pa > pb : a > b;
    });
    for (const qsizetype index : order) {
        const TextEdit &edit{edits.at(index)};
        text.replace(edit.position, edit.count, edit.text);
    }
    return text;
}

TextEdit difference(const QString &from, const QString &to)
{
    const qsizetype shorter{std::min(from.size(), to.size())};
    const QStringView a{QStringView{from}.first(shorter)};
    const QStringView b{QStringView{to}.first(shorter)};
    const qsizetype head{std::ranges::mismatch(a, b).in1 - a.begin()};
    qsizetype tail{0};
    while (tail < shorter - head && from.at(from.size() - 1 - tail) == to.at(to.size() - 1 - tail)) {
        ++tail;
    }
    return {.position = head, .count = from.size() - head - tail, .text = to.sliced(head, to.size() - head - tail)};
}

qint64 mapped(const QList<TextEdit> &edits, qint64 position)
{
    qint64 shift{0};
    for (const TextEdit &edit : edits) {
        if (edit.position + edit.count <= position && (edit.count > 0 || edit.position <= position)) {
            shift += edit.text.size() - edit.count;
        }
    }
    return position + shift;
}

qint32 elementStartingAt(const Source &source, qint64 position)
{
    const auto found{std::ranges::find(source.elements, position, &Element::start)};
    return found == source.elements.end() ? -1 : static_cast<qint32>(found - source.elements.begin());
}

qint32 elementHolding(const Source &source, qint64 position)
{
    qint32 found{-1};
    for (qint32 index{0}; index < source.elements.size(); ++index) {
        const Element &element{source.elements.at(index)};
        if (element.start > position) {
            break;
        }
        if (element.selectable() && position < element.close) {
            found = index;
        }
    }
    return found;
}

QList<qint32> children(const Source &source, qint32 index)
{
    QList<qint32> found;
    for (qint32 at{index + 1}; at < source.elements.size(); ++at) {
        if (source.elements.at(at).parent == index) {
            found.emplace_back(at);
        }
        if (index >= 0 && source.elements.at(at).start >= source.elements.at(index).close) {
            break;
        }
    }
    return found;
}

bool holds(const Source &source, qint32 ancestor, qint32 index)
{
    for (qint32 at{source.elements.at(index).parent}; at >= 0; at = source.elements.at(at).parent) {
        if (at == ancestor) {
            return true;
        }
    }
    return false;
}

QList<qint32> outermost(const Source &source, QList<qint32> indices)
{
    std::ranges::sort(indices);
    const auto repeated{std::ranges::unique(indices)};
    indices.erase(repeated.begin(), repeated.end());
    QList<qint32> kept;
    for (const qint32 index : indices) {
        if (std::ranges::none_of(indices, [&](qint32 other) { return holds(source, other, index); })) {
            kept.emplace_back(index);
        }
    }
    return kept;
}

QList<TextEdit> replaceColor(const QString &text, const Source &source, const QColor &from, const QString &to)
{
    QList<TextEdit> edits;
    for (const auto &value : colorValues(text, source)) {
        if (const QColor color{colorAt(text, value)}; color.isValid() && color.rgba() == from.rgba()) {
            edits.emplace_back(TextEdit{.position = value.first, .count = value.second - value.first, .text = to});
        }
    }
    // A value found twice (an attribute and the same in a sheet cannot overlap; a style's might): once.
    const auto repeated{std::ranges::unique(edits, {}, &TextEdit::position)};
    edits.erase(repeated.begin(), repeated.end());
    return edits;
}

QList<QColor> colors(const QString &text, const Source &source)
{
    QList<std::pair<qint64, QColor>> found;
    for (const auto &value : colorValues(text, source)) {
        if (const QColor color{colorAt(text, value)}; color.isValid()) {
            found.emplace_back(value.first, color);
        }
    }
    QList<QColor> colors;
    for (const auto &[position, color] : found) {
        if (!colors.contains(color)) {
            colors.emplace_back(color);
        }
    }
    return colors;
}

QList<qint32> elementsAt(QSvgRenderer &renderer, const Source &source, QPointF point, qreal scale)
{
    QList<qint32> found;
    for (auto index{static_cast<qint32>(source.elements.size()) - 1}; index >= 0; --index) {
        const Element &element{source.elements.at(index)};
        if (element.selectable() && element.name != u"g" && hits(renderer, element, point, scale)) {
            found.emplace_back(index);
        }
    }
    return found;
}

qint32 elementAt(QSvgRenderer &renderer, const Source &source, QPointF point, qreal scale)
{
    for (auto index{static_cast<qint32>(source.elements.size()) - 1}; index >= 0; --index) {
        const Element &element{source.elements.at(index)};
        if (element.selectable() && element.name != u"g" && hits(renderer, element, point, scale)) {
            return index;
        }
    }
    return -1;
}

} // namespace svg
