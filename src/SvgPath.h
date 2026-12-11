#pragma once

#include "SvgSource.h"

#include <QList>
#include <QPainterPath>
#include <QPointF>

#include <optional>

// A path's data as commands to edit: absolute, M L C Q Z only (H, V, S, T
// and arcs made into them), and the shapes as paths.
namespace svg
{

struct PathCommand {
    // M and L: the point; C: two controls and the point; Q: a control and the point; Z: none.
    QList<QPointF> points;
    char16_t type{u'M'};
};

using Path = QList<PathCommand>;

// A point to drag: a command's anchor (its last point) or control.
struct PathNode {
    QPointF point;
    qint32 command{0};
    qint32 index{0};
    bool anchor{false};
};

// The segment nearest a point: the command drawing it, how far along (0–1) and how far away.
struct SegmentHit {
    qreal t{0};
    qreal distance{0};
    qint32 command{-1};
};

// `d` as commands; what cannot be read ends it.
[[nodiscard]] Path parsePath(QStringView d);

// `path` written as `d`.
[[nodiscard]] QString pathText(const Path &path, qint32 decimals = 3);

[[nodiscard]] QPainterPath painterPath(const Path &path);
[[nodiscard]] Path pathOf(const QPainterPath &path);

// The outline `element` draws in its own units (a shape or a path); none for anything else.
[[nodiscard]] std::optional<QPainterPath> shapePath(const QString &text, const Element &element);

[[nodiscard]] Path transformed(Path path, const QTransform &matrix);

// Where the segment `command` draws starts.
[[nodiscard]] QPointF startOf(const Path &path, qint32 command);

[[nodiscard]] QList<PathNode> nodes(const Path &path);

// The node moved to `to`; an anchor takes its controls along.
[[nodiscard]] Path moveNode(Path path, qint32 command, qint32 index, QPointF to);

// The anchor of `command` taken out, the segments beside it joined.
[[nodiscard]] Path removeNode(Path path, qint32 command);

[[nodiscard]] SegmentHit nearestSegment(const Path &path, QPointF point);

// The segment `command` cut in two at `t`: a new anchor there, the curve kept.
[[nodiscard]] Path splitSegment(Path path, qint32 command, qreal t);

// A length or number as written ("12", "12px", "1e2"); 0 when it is not one.
[[nodiscard]] qreal lengthOf(QStringView value);

} // namespace svg
