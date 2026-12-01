#pragma once

#include <QColor>
#include <QList>
#include <QPointF>
#include <QString>

class QSvgRenderer;

#include <expected>

// An SVG's text as Kode edits it: its elements where they are in the text,
// a copy to draw (each element named, hidden ones hidden), and the edits
// that change a color there.
namespace svg
{

// An attribute's value at [start, end) of the text.
struct Attribute {
    QString name;
    qint64 start{0};
    qint64 end{0};
};

struct Element {
    static constexpr quint64 Selectable{1U};
    static constexpr quint64 OwnId{2U};

    [[nodiscard]] bool selectable() const noexcept { return (flags & Selectable) != 0U; }
    [[nodiscard]] const Attribute *attribute(const QString &name) const;

    // The tag's name, its id (or the one the copy gives it) and what a list shows (inkscape:label, id or name).
    QString name;
    QString id;
    QString label;
    QList<Attribute> attributes;
    // '<', after the name, after '>'.
    qint64 start{0};
    qint64 nameEnd{0};
    qint64 end{0};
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

// The colors an element's look takes.
[[nodiscard]] const QStringList &colorProperties();

// `text`'s elements; the reader's error when it is not well-formed XML.
[[nodiscard]] std::expected<Source, QString> parse(const QString &text);

// `text` with each <clipPath> as the <mask> it amounts to (its shapes white), which Qt draws: Qt has no clipPath.
[[nodiscard]] QString masked(const QString &text);

// `text` to draw: each element without an id given one (its `id`), those of `hidden` not shown. Masked.
[[nodiscard]] QByteArray drawn(const QString &text, const Source &source, const QList<qint32> &hidden);

// What `element` itself declares for `property` (its style first); empty: inherited.
[[nodiscard]] QString declared(const QString &text, const Element &element, const QString &property);

// `property` of `element` set to `value` where it is declared (its style, else the attribute), else added.
[[nodiscard]] TextEdit setProperty(const QString &text, const Element &element, const QString &property, const QString &value);

// Every color of the text equal to `from` (attributes, styles and sheets) as `to`, in order.
[[nodiscard]] QList<TextEdit> replaceColor(const QString &text, const Source &source, const QColor &from, const QString &to);

// The colors the text uses, each once, by first use.
[[nodiscard]] QList<QColor> colors(const QString &text, const Source &source);

// The topmost shape at `point` of the view box drawn by `renderer` (drawn(source)), `scale` screen pixels a
// unit; -1: none.
[[nodiscard]] qint32 elementAt(QSvgRenderer &renderer, const Source &source, QPointF point, qreal scale);

} // namespace svg
