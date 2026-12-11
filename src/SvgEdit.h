#pragma once

#include "SvgSource.h"

#include <optional>

// The edits of an SVG's structure, made in its text: copies, order, groups,
// new elements, ids and contents.
namespace svg
{

// Where an inherited value comes from.
struct Origin {
    static constexpr qint32 Sheet{-2};
    static constexpr qint32 None{-1};
};

// The indentation one level adds (the file's own: its first indented element's), two spaces when none.
[[nodiscard]] QString indentUnit(const QString &text, const Source &source);

// The elements of `indices` as an SVG of their own, with what they use from elsewhere (gradients, …) in <defs>.
[[nodiscard]] QString
fragment(const QString &text, const Source &source, const QList<qint32> &indices, const QString &viewBox);

// `pasted`'s elements (an SVG, or elements alone) after `after` (-1: last in the root), their ids made unique.
[[nodiscard]] std::expected<Change, QString>
paste(const QString &text, const Source &source, qint32 after, const QString &pasted);

// A copy of each of `indices` after it, moved by its offset (its parent's units; none when null), ids unique.
[[nodiscard]] Change
duplicate(const QString &text, const Source &source, const QList<qint32> &indices, const QList<QPointF> &offsets);

// `index` among its drawn siblings: `step` places later (drawn above) or earlier.
[[nodiscard]] Change reorder(const QString &text, const Source &source, qint32 index, qint32 step);

// `index` put before or after `target`.
[[nodiscard]] Change moveTo(const QString &text, const Source &source, qint32 index, qint32 target, bool after);

// The elements of `indices` with the parent of the last one, in a <g> where that one was.
[[nodiscard]] Change group(const QString &text, const Source &source, const QList<qint32> &indices);

// The group's children in its place: its transform before theirs, its look to those without their own.
[[nodiscard]] Change ungroup(const QString &text, const Source &source, qint32 index);

// The elements of `indices` taken out.
[[nodiscard]] QList<TextEdit> removeAll(const QString &text, const Source &source, const QList<qint32> &indices);

// `element` (its text) as the last child of `parent` (-1: the root).
[[nodiscard]] Change insert(const QString &text, const Source &source, qint32 parent, const QString &element);

// `element` (its text) right after `index`, as its sibling.
[[nodiscard]] Change insertAfter(const QString &text, const Source &source, qint32 index, const QString &element);

// The element's id as `id`, with every reference to it (url(#…), href="#…").
[[nodiscard]] QList<TextEdit> renameId(const QString &text, const Source &source, qint32 index, const QString &id);

// The text inside `element` when it holds no element; none otherwise.
[[nodiscard]] std::optional<QString> contentOf(const QString &text, const Source &source, qint32 index);
[[nodiscard]] QList<TextEdit> setContent(const QString &text, const Element &element, const QString &content);
// A text's lines: its content, or each of its <tspan>s' when it holds only those; none otherwise.
[[nodiscard]] std::optional<QString> linesOf(const QString &text, const Source &source, qint32 index);
// `lines` as the text's content: one line as text, several as a <tspan> each, one under another.
[[nodiscard]] QList<TextEdit> setLines(const QString &text, const Element &element, const QString &lines);

// Where `index` gets `property` from when it does not declare it: an ancestor, Origin::Sheet or Origin::None.
[[nodiscard]] qint32 inheritedFrom(const QString &text, const Source &source, qint32 index, const QString &property);

// The element a reference (url(#id), #id) names; -1: none.
[[nodiscard]] qint32 referenced(const Source &source, QStringView reference);

// A gradient's stops (or those of the one it refers to by href).
[[nodiscard]] QList<qint32> stopsOf(const QString &text, const Source &source, qint32 gradient);

// The ids the text uses.
[[nodiscard]] QStringList idsOf(const Source &source);

// `part` with each id `taken` has renamed (and its references in `part`), the new ones then taken.
[[nodiscard]] QString withUniqueIds(QString part, QStringList &taken);

} // namespace svg
