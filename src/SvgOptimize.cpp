#include "SvgOptimize.h"

#include "SvgEdit.h"

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace svg
{

namespace
{

// Editors' namespaces: their elements and attributes draw nothing.
bool editorName(QStringView name)
{
    static const QStringList prefixes{
        u"inkscape:"_s,
        u"sodipodi:"_s,
        u"sketch:"_s,
        u"rdf:"_s,
        u"cc:"_s,
        u"dc:"_s,
        u"serif:"_s,
        u"figma:"_s,
    };
    return std::ranges::any_of(prefixes, [name](const QString &prefix) { return name.startsWith(prefix); });
}

bool editorNamespace(QStringView name)
{
    static const QStringList declarations{
        u"xmlns:inkscape"_s,
        u"xmlns:sodipodi"_s,
        u"xmlns:sketch"_s,
        u"xmlns:rdf"_s,
        u"xmlns:cc"_s,
        u"xmlns:dc"_s,
        u"xmlns:serif"_s,
        u"xmlns:figma"_s,
    };
    return declarations.contains(name);
}

QString withoutComments(const QString &text)
{
    static const QRegularExpression comment{u"<!--.*?-->[ \\t]*\\n?"_s, QRegularExpression::DotMatchesEverythingOption};
    QString out{text};
    return out.remove(comment);
}

QString withoutEditorData(const QString &text)
{
    const auto source{parse(text)};
    if (!source) {
        return text;
    }
    QList<TextEdit> edits;
    QList<qint32> removed;
    for (qint32 index{0}; index < source->elements.size(); ++index) {
        const Element &element{source->elements.at(index)};
        const bool editors{
            element.name == u"metadata"_s || editorName(element.name) ||
            editorName(text.sliced(element.start + 1, element.nameEnd - element.start - 1))
        };
        if (editors) {
            removed.emplace_back(index);
            continue;
        }
        for (const Attribute &attribute : element.attributes) {
            if (editorName(attribute.name) || editorNamespace(attribute.name)) {
                edits.emplace_back(
                    TextEdit{.position = attribute.at, .count = attribute.end + 1 - attribute.at, .text = {}}
                );
            }
        }
    }
    const QList<qint32> outer{outermost(*source, removed)};
    // An attribute inside an element going is gone with it.
    edits.removeIf([&](const TextEdit &edit) {
        return std::ranges::any_of(outer, [&](qint32 index) {
            const Element &element{source->elements.at(index)};
            return edit.position >= element.start && edit.position < element.close;
        });
    });
    edits.append(removeAll(text, *source, outer));
    return applied(text, edits);
}

// Elements that draw nothing taken out, until none is left: a group emptied may empty its own.
QString withoutEmpty(QString text, bool groups, bool definitions)
{
    while (true) {
        const auto source{parse(text)};
        if (!source) {
            return text;
        }
        const QString all{text};
        QList<qint32> removed;
        for (qint32 index{0}; index < source->elements.size(); ++index) {
            const Element &element{source->elements.at(index)};
            const bool hasChildren{!children(*source, index).isEmpty()};
            const bool referencedId{(element.flags & Element::OwnId) != 0U && (all.contains(u"#%1"_s.arg(element.id)))};
            const bool emptyGroup{groups && element.name == u"g"_s && !hasChildren && !referencedId};
            const bool emptyDefs{definitions && element.name == u"defs"_s && !hasChildren};
            const qint32 parent{element.parent};
            const bool unused{
                definitions && parent >= 0 && source->elements.at(parent).name == u"defs"_s &&
                (element.flags & Element::OwnId) != 0U && !referencedId
            };
            if (emptyGroup || emptyDefs || unused) {
                removed.emplace_back(index);
            }
        }
        if (removed.isEmpty()) {
            return text;
        }
        text = applied(text, removeAll(text, *source, removed));
    }
}

QString rounded(const QString &text, qint32 decimals)
{
    static const QRegularExpression value{
        uR"re(\s(d|points|transform|viewBox|x|y|x1|y1|x2|y2|cx|cy|r|rx|ry|width|height|offset|stroke-width|opacity|fill-opacity|stroke-opacity|fx|fy)\s*=\s*"([^"]*)")re"_s
    };
    // Only numbers with a point: an arc's flags ("011") have none.
    static const QRegularExpression decimal{uR"re(-?\d*\.\d+(?:[eE][-+]?\d+)?)re"_s};
    QList<TextEdit> edits;
    for (auto matches{value.globalMatch(text)}; matches.hasNext();) {
        const auto match{matches.next()};
        QString written{match.captured(2)};
        QList<TextEdit> inside;
        for (auto numbers{decimal.globalMatch(written)}; numbers.hasNext();) {
            const auto number{numbers.next()};
            QString shorter{svg::number(number.captured().toDouble(), decimals)};
            // A point needs no zero before it.
            if (shorter.startsWith(u"0."_s)) {
                shorter.remove(0, 1);
            } else if (shorter.startsWith(u"-0."_s)) {
                shorter.remove(1, 1);
            }
            // Two numbers once apart by their points ("1.5.5") need a space if a digit now touches a digit.
            const bool joins{
                number.capturedStart() > 0 && written.at(number.capturedStart() - 1).isDigit() &&
                (shorter.at(0).isDigit())
            };
            inside.emplace_back(
                TextEdit{
                    .position = number.capturedStart(),
                    .count = number.capturedLength(),
                    .text = joins ? u' ' + shorter : shorter
                }
            );
        }
        if (!inside.isEmpty()) {
            written = applied(written, inside);
            edits.emplace_back(
                TextEdit{.position = match.capturedStart(2), .count = match.capturedLength(2), .text = written}
            );
        }
    }
    return applied(text, edits);
}

QString shortColors(const QString &text)
{
    static const QRegularExpression color{u"#([0-9a-fA-F])\\1([0-9a-fA-F])\\2([0-9a-fA-F])\\3(?![0-9a-fA-F])"_s};
    QString out{text};
    return out.replace(color, u"#\\1\\2\\3"_s);
}

} // namespace

QString optimized(const QString &text, const Optimizing &how)
{
    if (!parse(text)) {
        return text;
    }
    QString out{text};
    if (how.comments) {
        out = withoutComments(out);
    }
    if (how.editorData) {
        out = withoutEditorData(out);
    }
    if (how.emptyGroups || how.unusedDefinitions) {
        out = withoutEmpty(out, how.emptyGroups, how.unusedDefinitions);
    }
    if (how.decimals >= 0) {
        out = rounded(out, how.decimals);
    }
    if (how.colors) {
        out = shortColors(out);
    }
    // Whatever went wrong, the original stays.
    return parse(out) ? out : text;
}

} // namespace svg
