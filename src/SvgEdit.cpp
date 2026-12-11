#include "SvgEdit.h"

#include <QRegularExpression>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace svg
{

namespace
{

// What a group passes to its children, which ungrouping gives those without their own.
const QStringList &inheritedProperties()
{
    static const QStringList properties{
        u"fill"_s,
        u"stroke"_s,
        u"stroke-width"_s,
        u"stroke-linecap"_s,
        u"stroke-linejoin"_s,
        u"stroke-dasharray"_s,
        u"stroke-opacity"_s,
        u"fill-opacity"_s,
        u"fill-rule"_s,
        u"opacity"_s,
        u"color"_s,
        u"font-family"_s,
        u"font-size"_s,
        u"font-weight"_s,
    };
    return properties;
}

QString elementText(const QString &text, const Element &element)
{
    return text.sliced(element.start, element.close - element.start);
}

// Each line after the first moved by `unit` in (`deeper`) or out.
QString shifted(const QString &part, const QString &unit, bool deeper)
{
    QStringList lines{part.split(u'\n')};
    for (qsizetype i{1}; i < lines.size(); ++i) {
        if (deeper) {
            lines[i].prepend(unit);
        } else if (lines.at(i).startsWith(unit)) {
            lines[i].remove(0, unit.size());
        }
    }
    return lines.join(u'\n');
}

// Where an element's text goes to sit after (or before) `target`, and what comes before it there.
struct Place {
    QString before;
    QString after;
    qint64 position{0};
};

Place placeBeside(const QString &text, const Element &target, bool after)
{
    const auto [first, last]{block(text, target)};
    if (first != target.start || last != target.close) {
        return {.before = indentOf(text, target), .after = u"\n"_s, .position = after ? last : first};
    }
    return {.before = {}, .after = {}, .position = after ? target.close : target.start};
}

// Inside `parent`, at its end: where a last child goes.
Place placeInside(const QString &text, const Source &source, const Element &parent)
{
    const QString unit{indentUnit(text, source)};
    const qint64 closeTag{text.lastIndexOf(u'<', parent.close - 1)};
    const qint64 lineStart{text.lastIndexOf(u'\n', closeTag - 1) + 1};
    if (QStringView{text}.sliced(lineStart, closeTag - lineStart).trimmed().isEmpty()) {
        return {.before = indentOf(text, parent) + unit, .after = u"\n"_s, .position = lineStart};
    }
    return {.before = {}, .after = {}, .position = closeTag};
}

// The ids `text` mentions as references.
QStringList referencesIn(QStringView part)
{
    static const QRegularExpression reference{uR"re((?:url\(\s*#|href\s*=\s*["']#)([^)"'\s]+))re"_s};
    QStringList found;
    for (auto matches{reference.globalMatchView(part)}; matches.hasNext();) {
        found.emplace_back(matches.next().captured(1));
    }
    return found;
}

QString renamedReferences(QString part, const QString &from, const QString &to)
{
    const QString escapedFrom{QRegularExpression::escape(from)};
    part.replace(QRegularExpression{uR"((url\(\s*#)%1(\s*\)))"_s.arg(escapedFrom)}, u"\\1%1\\2"_s.arg(to));
    part.replace(QRegularExpression{uR"((href\s*=\s*["']#)%1(["']))"_s.arg(escapedFrom)}, u"\\1%1\\2"_s.arg(to));
    return part;
}

// The root (the first element) or the element of `parent`.
const Element *container(const Source &source, qint32 parent)
{
    if (parent >= 0 && parent < source.elements.size() && !source.elements.at(parent).empty()) {
        return &source.elements.at(parent);
    }
    return source.elements.isEmpty() ? nullptr : &source.elements.constFirst();
}

} // namespace

QString indentUnit(const QString &text, const Source &source)
{
    const auto first{std::ranges::find(source.elements, 1, &Element::depth)};
    if (first == source.elements.end()) {
        return u"  "_s;
    }
    const QString indent{indentOf(text, *first)};
    return indent.isEmpty() ? u"  "_s : indent;
}

QStringList idsOf(const Source &source)
{
    QStringList ids;
    for (const Element &element : source.elements) {
        if ((element.flags & Element::OwnId) != 0U) {
            ids.emplace_back(element.id);
        }
    }
    return ids;
}

QString withUniqueIds(QString part, QStringList &taken)
{
    static const QRegularExpression idAttribute{uR"(\sid\s*=\s*["']([^"']+)["'])"_s};
    QList<std::pair<QString, QString>> renames;
    for (auto matches{idAttribute.globalMatch(part)}; matches.hasNext();) {
        const QString id{matches.next().captured(1)};
        if (!taken.contains(id)) {
            taken.emplace_back(id);
            continue;
        }
        qint32 n{2};
        while (taken.contains(u"%1-%2"_s.arg(id).arg(n))) {
            ++n;
        }
        const QString renamed{u"%1-%2"_s.arg(id).arg(n)};
        taken.emplace_back(renamed);
        renames.emplace_back(id, renamed);
    }
    for (const auto &[from, to] : renames) {
        part.replace(
            QRegularExpression{uR"((\sid\s*=\s*["'])%1(["']))"_s.arg(QRegularExpression::escape(from))},
            u"\\1%1\\2"_s.arg(to)
        );
        part = renamedReferences(part, from, to);
    }
    return part;
}

QString fragment(const QString &text, const Source &source, const QList<qint32> &indices, const QString &viewBox)
{
    const QList<qint32> chosen{outermost(source, indices)};
    QStringList pieces;
    for (const qint32 index : chosen) {
        pieces.emplace_back(elementText(text, source.elements.at(index)));
    }
    // What they use, and what that uses.
    QList<qint32> used;
    QStringList pending{referencesIn(pieces.join(u'\n'))};
    while (!pending.isEmpty()) {
        const qint32 index{referenced(source, u"#"_s + pending.takeLast())};
        const bool inside{std::ranges::any_of(chosen, [&](qint32 c) { return c == index || holds(source, c, index); })};
        if (index < 0 || inside || used.contains(index)) {
            continue;
        }
        used.emplace_back(index);
        pending.append(referencesIn(elementText(text, source.elements.at(index))));
    }
    std::ranges::sort(used);
    QString out{u"<svg xmlns=\"http://www.w3.org/2000/svg\""_s};
    if (text.contains(u"xlink:"_s)) {
        out += u" xmlns:xlink=\"http://www.w3.org/1999/xlink\""_s;
    }
    if (!viewBox.isEmpty()) {
        out += u" viewBox=\"%1\""_s.arg(viewBox);
    }
    out += u">\n"_s;
    if (!used.isEmpty()) {
        out += u"<defs>\n"_s;
        for (const qint32 index : used) {
            out += elementText(text, source.elements.at(index)) + u'\n';
        }
        out += u"</defs>\n"_s;
    }
    out += pieces.join(u'\n') + u"\n</svg>\n"_s;
    return out;
}

std::expected<Change, QString> paste(const QString &text, const Source &source, qint32 after, const QString &pasted)
{
    QString document{pasted.trimmed()};
    auto parsed{parse(document)};
    if (!parsed || parsed->elements.isEmpty() || parsed->elements.constFirst().name != u"svg"_s) {
        document =
            u"<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">%1</svg>"_s.arg(
                pasted
            );
        parsed = parse(document);
    }
    if (!parsed || parsed->elements.isEmpty()) {
        return std::unexpected{QObject::tr("What was copied is not SVG.")};
    }
    QStringList pieces;
    for (const qint32 child : children(*parsed, 0)) {
        const Element &element{parsed->elements.at(child)};
        // A file's metadata stays its own.
        if (element.name != u"metadata"_s && !element.name.contains(u':') && element.name != u"title"_s &&
            element.name != u"desc"_s && element.name != u"namedview"_s) {
            pieces.emplace_back(elementText(document, element));
        }
    }
    if (pieces.isEmpty()) {
        return std::unexpected{QObject::tr("What was copied has no elements.")};
    }
    QStringList taken{idsOf(source)};
    const QStringList unique{withUniqueIds(pieces.join(u"\u0001"_s), taken).split(u'\u0001')};
    const bool besides{after >= 0 && after < source.elements.size() && source.elements.at(after).parent >= 0};
    const Element *const root{container(source, -1)};
    if (root == nullptr) {
        return std::unexpected{QObject::tr("This SVG has no root element.")};
    }
    const Place place{besides ? placeBeside(text, source.elements.at(after), true) : placeInside(text, source, *root)};
    Change change;
    QString inserted;
    for (const QString &piece : unique) {
        change.chosen.emplace_back(place.position + inserted.size() + place.before.size());
        inserted += place.before + piece + place.after;
    }
    change.edits.emplace_back(TextEdit{.position = place.position, .count = 0, .text = inserted});
    return change;
}

Change duplicate(const QString &text, const Source &source, const QList<qint32> &indices, const QList<QPointF> &offsets)
{
    QStringList taken{idsOf(source)};
    Change change;
    for (const qint32 index : outermost(source, indices)) {
        const Element &element{source.elements.at(index)};
        const qsizetype at{indices.indexOf(index)};
        const QPointF offset{at >= 0 && at < offsets.size() ? offsets.at(at) : QPointF{}};
        QString copy{elementText(text, element)};
        if (!offset.isNull()) {
            const TextEdit moved{translate(text, element, offset)};
            const QString movedText{applied(text, {moved})};
            copy = movedText.sliced(element.start, element.close - element.start + moved.text.size() - moved.count);
        }
        copy = withUniqueIds(copy, taken);
        const Place place{placeBeside(text, element, true)};
        change.edits.emplace_back(
            TextEdit{.position = place.position, .count = 0, .text = place.before + copy + place.after}
        );
        change.chosen.emplace_back(place.before.size());
    }
    // Each copy's start once every copy before it is in.
    for (qsizetype i{0}; i < change.edits.size(); ++i) {
        const TextEdit &edit{change.edits.at(i)};
        qint64 shift{0};
        for (const TextEdit &other : change.edits) {
            if (other.position < edit.position) {
                shift += other.text.size();
            }
        }
        change.chosen[i] += edit.position + shift;
    }
    return change;
}

Change moveTo(const QString &text, const Source &source, qint32 index, qint32 target, bool after)
{
    if (index == target || index < 0 || target < 0 || holds(source, index, target)) {
        return {};
    }
    const Element &element{source.elements.at(index)};
    const Element &destination{source.elements.at(target)};
    const auto [from, to]{block(text, element)};
    const Place place{placeBeside(text, destination, after)};
    const TextEdit removal{.position = from, .count = to - from, .text = {}};
    const TextEdit insertion{
        .position = place.position,
        .count = 0,
        .text = place.before + elementText(text, element) + place.after
    };
    const qint64 start{mapped({removal}, place.position) + place.before.size()};
    return {.edits = {removal, insertion}, .chosen = {start}};
}

Change reorder(const QString &text, const Source &source, qint32 index, qint32 step)
{
    if (index < 0 || step == 0) {
        return {};
    }
    QList<qint32> siblings{children(source, source.elements.at(index).parent)};
    siblings.removeIf([&](qint32 at) { return at != index && !source.elements.at(at).selectable(); });
    const auto here{static_cast<qint32>(siblings.indexOf(index))};
    const qint32 there{std::clamp(here + step, 0, static_cast<qint32>(siblings.size()) - 1)};
    if (here < 0 || there == here) {
        return {};
    }
    return moveTo(text, source, index, siblings.at(there), there > here);
}

Change group(const QString &text, const Source &source, const QList<qint32> &indices)
{
    QList<qint32> chosen{outermost(source, indices)};
    if (chosen.isEmpty()) {
        return {};
    }
    const qint32 parent{source.elements.at(chosen.constLast()).parent};
    chosen.removeIf([&](qint32 at) { return source.elements.at(at).parent != parent; });
    const Element &topmost{source.elements.at(chosen.constLast())};
    const QString unit{indentUnit(text, source)};
    const QString indent{indentOf(text, topmost)};
    QString grouped{u"<g>"_s};
    for (const qint32 index : chosen) {
        grouped += u'\n' + indent + unit + shifted(elementText(text, source.elements.at(index)), unit, true);
    }
    grouped += u'\n' + indent + u"</g>"_s;
    Change change;
    for (const qint32 index : chosen.first(chosen.size() - 1)) {
        change.edits.emplace_back(remove(text, source.elements.at(index)));
    }
    const qint64 start{mapped(change.edits, topmost.start)};
    change.edits.emplace_back(
        TextEdit{.position = topmost.start, .count = topmost.close - topmost.start, .text = grouped}
    );
    change.chosen = {start};
    return change;
}

Change ungroup(const QString &text, const Source &source, qint32 index)
{
    if (index < 0 || source.elements.at(index).name != u"g"_s) {
        return {};
    }
    const Element &group{source.elements.at(index)};
    const QString unit{indentUnit(text, source)};
    const QString indent{indentOf(text, group)};
    const QString groupTransform{attributeValue(text, group, u"transform"_s)};
    QStringList pieces;
    for (const qint32 child : children(source, index)) {
        const Element &element{source.elements.at(child)};
        QList<TextEdit> edits;
        if (!groupTransform.isEmpty()) {
            const QString own{attributeValue(text, element, u"transform"_s)};
            edits.append(setAttribute(
                text,
                element,
                u"transform"_s,
                own.isEmpty() ? groupTransform : groupTransform + u' ' + own
            ));
        }
        for (const QString &property : inheritedProperties()) {
            const QString value{declared(text, group, property)};
            if (!value.isEmpty() && declared(text, element, property).isEmpty()) {
                edits.emplace_back(setProperty(text, element, property, value));
            }
        }
        const QString changed{applied(text, edits)};
        const qint64 grown{changed.size() - text.size()};
        pieces.emplace_back(shifted(changed.sliced(element.start, element.close - element.start + grown), unit, false));
    }
    Change change;
    QString replacement;
    for (const QString &piece : pieces) {
        if (!replacement.isEmpty()) {
            replacement += u'\n' + indent;
        }
        change.chosen.emplace_back(group.start + replacement.size());
        replacement += piece;
    }
    change.edits.emplace_back(
        TextEdit{.position = group.start, .count = group.close - group.start, .text = replacement}
    );
    return change;
}

QList<TextEdit> removeAll(const QString &text, const Source &source, const QList<qint32> &indices)
{
    QList<TextEdit> edits;
    for (const qint32 index : outermost(source, indices)) {
        edits.emplace_back(remove(text, source.elements.at(index)));
    }
    return edits;
}

Change insert(const QString &text, const Source &source, qint32 parent, const QString &element)
{
    const Element *const into{container(source, parent)};
    if (into == nullptr) {
        return {};
    }
    const Place place{placeInside(text, source, *into)};
    return {
        .edits = {{.position = place.position, .count = 0, .text = place.before + element + place.after}},
        .chosen = {place.position + place.before.size()}
    };
}

Change insertAfter(const QString &text, const Source &source, qint32 index, const QString &element)
{
    if (index < 0 || index >= source.elements.size()) {
        return {};
    }
    const Place place{placeBeside(text, source.elements.at(index), true)};
    return {
        .edits = {{.position = place.position, .count = 0, .text = place.before + element + place.after}},
        .chosen = {place.position + place.before.size()}
    };
}

QList<TextEdit> renameId(const QString &text, const Source &source, qint32 index, const QString &id)
{
    const Element &element{source.elements.at(index)};
    if ((element.flags & Element::OwnId) == 0U || id.isEmpty()) {
        return setAttribute(text, element, u"id"_s, id);
    }
    const QString renamed{renamedReferences(text, element.id, id)};
    const auto parsed{parse(renamed)};
    if (!parsed || parsed->elements.size() != source.elements.size()) {
        return {};
    }
    return {difference(text, applied(renamed, setAttribute(renamed, parsed->elements.at(index), u"id"_s, id)))};
}

std::optional<QString> contentOf(const QString &text, const Source &source, qint32 index)
{
    const Element &element{source.elements.at(index)};
    if (element.empty()) {
        return QString{};
    }
    if (!children(source, index).isEmpty()) {
        return std::nullopt;
    }
    const qint64 closeTag{text.lastIndexOf(u'<', element.close - 1)};
    QString content{text.sliced(element.end, closeTag - element.end)};
    return content.replace(u"&lt;"_s, u"<"_s)
        .replace(u"&gt;"_s, u">"_s)
        .replace(u"&quot;"_s, u"\""_s)
        .replace(u"&amp;"_s, u"&"_s);
}

QList<TextEdit> setContent(const QString &text, const Element &element, const QString &content)
{
    QString written{content};
    written.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s);
    if (element.empty()) {
        // "/>" opened up.
        return {{.position = element.close - 2, .count = 2, .text = u">%1</%2>"_s.arg(written, element.name)}};
    }
    const qint64 closeTag{text.lastIndexOf(u'<', element.close - 1)};
    return {{.position = element.end, .count = closeTag - element.end, .text = written}};
}

std::optional<QString> linesOf(const QString &text, const Source &source, qint32 index)
{
    if (auto content{contentOf(text, source, index)}) {
        return content;
    }
    QStringList lines;
    for (const qint32 child : children(source, index)) {
        auto line{source.elements.at(child).name == u"tspan"_s ? contentOf(text, source, child) : std::nullopt};
        if (!line) {
            return std::nullopt;
        }
        lines.emplace_back(std::move(*line));
    }
    return lines.join(u'\n');
}

QList<TextEdit> setLines(const QString &text, const Element &element, const QString &lines)
{
    if (!lines.contains(u'\n')) {
        return setContent(text, element, lines);
    }
    const QString x{attributeValue(text, element, u"x"_s)};
    QString written;
    bool first{true};
    for (QString line : lines.split(u'\n')) {
        line.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s);
        written += u"<tspan x=\"%1\"%2>%3</tspan>"_s
                       .arg(x.isEmpty() ? u"0"_s : x, first ? QString{} : u" dy=\"1.2em\""_s, line);
        first = false;
    }
    if (element.empty()) {
        return {{.position = element.close - 2, .count = 2, .text = u">%1</%2>"_s.arg(written, element.name)}};
    }
    const qint64 closeTag{text.lastIndexOf(u'<', element.close - 1)};
    return {{.position = element.end, .count = closeTag - element.end, .text = written}};
}

qint32 inheritedFrom(const QString &text, const Source &source, qint32 index, const QString &property)
{
    for (qint32 at{source.elements.at(index).parent}; at >= 0; at = source.elements.at(at).parent) {
        if (!declared(text, source.elements.at(at), property).isEmpty()) {
            return at;
        }
    }
    const QRegularExpression declaration{u"(?:^|[;{\\s])%1\\s*:"_s.arg(QRegularExpression::escape(property))};
    const bool inSheet{std::ranges::any_of(source.sheets, [&](const auto &sheet) {
        return QStringView{text}.sliced(sheet.first, sheet.second - sheet.first).contains(declaration);
    })};
    return inSheet ? Origin::Sheet : Origin::None;
}

qint32 referenced(const Source &source, QStringView reference)
{
    static const QRegularExpression id{uR"(^\s*(?:url\(\s*)?#([^)\s]+))"_s};
    const auto match{id.matchView(reference)};
    if (!match.hasMatch()) {
        return -1;
    }
    const QString name{match.captured(1)};
    const auto found{std::ranges::find_if(source.elements, [&](const Element &element) {
        return (element.flags & Element::OwnId) != 0U && element.id == name;
    })};
    return found == source.elements.end() ? -1 : static_cast<qint32>(found - source.elements.begin());
}

QList<qint32> stopsOf(const QString &text, const Source &source, qint32 gradient)
{
    QList<qint32> visited;
    for (qint32 at{gradient}; at >= 0 && !visited.contains(at);) {
        visited.emplace_back(at);
        QList<qint32> stops{children(source, at)};
        stops.removeIf([&](qint32 child) { return source.elements.at(child).name != u"stop"_s; });
        if (!stops.isEmpty()) {
            return stops;
        }
        const Element &element{source.elements.at(at)};
        const QString href{attributeValue(text, element, u"href"_s)};
        at = referenced(source, href.isEmpty() ? attributeValue(text, element, u"xlink:href"_s) : href);
    }
    return {};
}

} // namespace svg
