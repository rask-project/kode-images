#pragma once

#include <QColor>
#include <QList>
#include <QPointF>
#include <QString>
#include <QTransform>

class QSvgRenderer;

#include <expected>

// An SVG's text as Kode edits it: its elements where they are in the text,
// a copy to draw (each element named, hidden ones hidden), and the edits
// that change a color there.
namespace svg
{

// An attribute's value at [start, end) of the text; `at` the space before its name.
struct Attribute {
    QString name;
    qint64 at{0};
    qint64 start{0};
    qint64 end{0};
};

struct Element {
    static constexpr quint64 Selectable{1U};
    static constexpr quint64 OwnId{2U};

    [[nodiscard]] bool selectable() const noexcept { return (flags & Selectable) != 0U; }
    [[nodiscard]] const Attribute *attribute(const QString &name) const;
    // Written as <name/>: no content.
    [[nodiscard]] bool empty() const noexcept { return close == end; }

    // The tag's name, its id (or the one the copy gives it) and what a list shows (inkscape:label, id or name).
    QString name;
    QString id;
    QString label;
    QList<Attribute> attributes;
    // '<', after the name, after '>', after its end tag (its '/>' when empty).
    qint64 start{0};
    qint64 nameEnd{0};
    qint64 end{0};
    qint64 close{0};
    quint64 flags{0};
    qint32 parent{-1};
    qint32 depth{0};
};

struct Source {
    QList<Element> elements;
    // <style> sheets' text, [start, end) each.
    QList<std::pair<qint64, qint64>> sheets;
};

// A change of the text: [position, position + count) replaced by `text`.
struct TextEdit {
    qint64 position{0};
    qint64 count{0};
    QString text;
};

// A change made of edits, and where (in the text after it) the elements to choose then start.
struct Change {
    QList<TextEdit> edits;
    QList<qint64> chosen;
};

// The colors an element's look takes.
[[nodiscard]] const QStringList &colorProperties();

// `text`'s elements; the reader's error when it is not well-formed XML.
[[nodiscard]] std::expected<Source, QString> parse(const QString &text);

// `text` with each <clipPath> as the <mask> it amounts to (its shapes white), which Qt draws: Qt has no clipPath.
[[nodiscard]] QString masked(const QString &text);

// `text` to draw: each element without an id given one (its `id`), those of `hidden` not shown, `changes` made
// (each apart from the others and the ids). Masked.
[[nodiscard]] QByteArray
drawn(const QString &text, const Source &source, const QList<qint32> &hidden, const QList<TextEdit> &changes = {});

// What `element` itself declares for `property` (its style first); empty: inherited.
[[nodiscard]] QString declared(const QString &text, const Element &element, const QString &property);

// `property` of `element` set to `value` where it is declared (its style, else the attribute), else added.
[[nodiscard]] TextEdit
setProperty(const QString &text, const Element &element, const QString &property, const QString &value);

// `property` of `element` no longer declared by it (its style's, its attribute); empty: nothing to do.
[[nodiscard]] QList<TextEdit> clearProperty(const QString &text, const Element &element, const QString &property);

// The attribute `name` of `element` as written; empty: none.
[[nodiscard]] QString attributeValue(const QString &text, const Element &element, const QString &name);

// The attribute `name` of `element` set to `value` (escaped), added when missing, removed when `value` is empty.
[[nodiscard]] QList<TextEdit>
setAttribute(const QString &text, const Element &element, const QString &name, const QString &value);

// `element` taken out, with its line when it is alone on it.
[[nodiscard]] TextEdit remove(const QString &text, const Element &element);

// Where remove() takes `element` from: [first, second).
[[nodiscard]] std::pair<qint64, qint64> block(const QString &text, const Element &element);

// The indentation of the line `element` starts on.
[[nodiscard]] QString indentOf(const QString &text, const Element &element);

// `element` moved by `by`, in its parent's units: a translate before its transform (added to one there).
[[nodiscard]] TextEdit translate(const QString &text, const Element &element, QPointF by);

// `element`'s transform followed by `by` (its parent's units): merged into a leading translate or matrix, else
// written before it.
[[nodiscard]] TextEdit transform(const QString &text, const Element &element, const QTransform &by);

// An SVG transform list as a matrix (a point mapped by the last one listed first, as SVG does).
[[nodiscard]] QTransform transformOf(QStringView value);

// `matrix` as SVG writes it: translate(), scale() or matrix().
[[nodiscard]] QString transformText(const QTransform &matrix);

// A number as short as it can be written, to `decimals` places.
[[nodiscard]] QString number(qreal value, qint32 decimals = 3);

// `value` safe in an attribute's double quotes.
[[nodiscard]] QString escaped(QString value);

// `text` with `edits` made (apart from each other; at one position, in their order).
[[nodiscard]] QString applied(QString text, QList<TextEdit> edits);

// The one edit that makes `to` of `from`: what lies between their common start and end.
[[nodiscard]] TextEdit difference(const QString &from, const QString &to);

// Where `position` of the text is once `edits` are made (before an insertion at it: after).
[[nodiscard]] qint64 mapped(const QList<TextEdit> &edits, qint64 position);

// The element starting at `position`; -1: none.
[[nodiscard]] qint32 elementStartingAt(const Source &source, qint64 position);

// The innermost selectable element whose text holds `position`; -1: none.
[[nodiscard]] qint32 elementHolding(const Source &source, qint64 position);

// `index`'s children, in order.
[[nodiscard]] QList<qint32> children(const Source &source, qint32 index);

// Whether `ancestor` holds `index`.
[[nodiscard]] bool holds(const Source &source, qint32 ancestor, qint32 index);

// `indices` without those another of them holds, in the text's order.
[[nodiscard]] QList<qint32> outermost(const Source &source, QList<qint32> indices);

// Every color of the text equal to `from` (attributes, styles and sheets) as `to`, in order.
[[nodiscard]] QList<TextEdit>
replaceColor(const QString &text, const Source &source, const QColor &from, const QString &to);

// The colors the text uses, each once, by first use.
[[nodiscard]] QList<QColor> colors(const QString &text, const Source &source);

// The topmost shape at `point` of the view box drawn by `renderer` (drawn(source)), `scale` screen pixels a
// unit; -1: none.
[[nodiscard]] qint32 elementAt(QSvgRenderer &renderer, const Source &source, QPointF point, qreal scale);

// Every shape at `point`, topmost first.
[[nodiscard]] QList<qint32> elementsAt(QSvgRenderer &renderer, const Source &source, QPointF point, qreal scale);

} // namespace svg
