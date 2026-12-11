#include "SvgPath.h"

#include <QLineF>
#include <QRegularExpression>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <ranges>

using namespace Qt::StringLiterals;

namespace svg
{

namespace
{

// Reads `d` a number or flag at a time.
struct Scanner {
    QStringView text;
    qsizetype at{0};

    void skip()
    {
        while (at < text.size() && (text.at(at).isSpace() || text.at(at) == u',')) {
            ++at;
        }
    }

    [[nodiscard]] bool atNumber()
    {
        skip();
        if (at >= text.size()) {
            return false;
        }
        const QChar c{text.at(at)};
        return c.isDigit() || c == u'-' || c == u'+' || c == u'.';
    }

    std::optional<qreal> number()
    {
        static const QRegularExpression pattern{uR"([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)"_s};
        if (!atNumber()) {
            return std::nullopt;
        }
        const auto match{
            pattern.matchView(text, at, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption)
        };
        if (!match.hasMatch()) {
            return std::nullopt;
        }
        at = match.capturedEnd();
        return match.capturedView().toDouble();
    }

    // An arc's flag: one character, "0" or "1", written with nothing after it as often as not.
    std::optional<bool> flag()
    {
        skip();
        if (at >= text.size() || (text.at(at) != u'0' && text.at(at) != u'1')) {
            return std::nullopt;
        }
        return text.at(at++) == u'1';
    }

    std::optional<QPointF> point(QPointF origin)
    {
        const auto x{number()};
        const auto y{x ? number() : std::nullopt};
        if (!y) {
            return std::nullopt;
        }
        return origin + QPointF{*x, *y};
    }
};

// Where a path being read is.
struct Reading {
    Path path;
    QPointF current;
    QPointF subpathStart;
    // The last control point, for S and T's reflection; the command it belongs to.
    QPointF control;
    char16_t controlOf{0};
};

// The arc from `from` to `to` as cubic curves (SVG's implementation notes, F.6), each at most a quarter turn.
QList<PathCommand> arcCurves(QPointF from, QPointF to, QPointF radii, qreal rotation, bool large, bool sweep)
{
    qreal rx{std::abs(radii.x())};
    qreal ry{std::abs(radii.y())};
    if (qFuzzyIsNull(rx) || qFuzzyIsNull(ry) || from == to) {
        return {{.points = {to}, .type = u'L'}};
    }
    const qreal phi{qDegreesToRadians(rotation)};
    const qreal cosPhi{std::cos(phi)};
    const qreal sinPhi{std::sin(phi)};
    const QPointF half{(from - to) / 2};
    const QPointF p{(cosPhi * half.x()) + (sinPhi * half.y()), (-sinPhi * half.x()) + (cosPhi * half.y())};
    const qreal lambda{((p.x() * p.x()) / (rx * rx)) + ((p.y() * p.y()) / (ry * ry))};
    if (lambda > 1) {
        rx *= std::sqrt(lambda);
        ry *= std::sqrt(lambda);
    }
    const qreal numerator{(rx * rx * ry * ry) - (rx * rx * p.y() * p.y()) - (ry * ry * p.x() * p.x())};
    const qreal denominator{(rx * rx * p.y() * p.y()) + (ry * ry * p.x() * p.x())};
    qreal factor{std::sqrt(std::max(0.0, numerator / denominator))};
    if (large == sweep) {
        factor = -factor;
    }
    const QPointF c{factor * rx * p.y() / ry, -factor * ry * p.x() / rx};
    const QPointF center{
        (cosPhi * c.x()) - (sinPhi * c.y()) + ((from.x() + to.x()) / 2),
        (sinPhi * c.x()) + (cosPhi * c.y()) + ((from.y() + to.y()) / 2)
    };
    const auto angle{[](QPointF u, QPointF v) {
        const qreal sign{(u.x() * v.y()) - (u.y() * v.x()) < 0 ? -1.0 : 1.0};
        const qreal dot{(u.x() * v.x()) + (u.y() * v.y())};
        const qreal length{std::hypot(u.x(), u.y()) * std::hypot(v.x(), v.y())};
        return sign * std::acos(std::clamp(dot / length, -1.0, 1.0));
    }};
    const QPointF u{(p.x() - c.x()) / rx, (p.y() - c.y()) / ry};
    const QPointF v{(-p.x() - c.x()) / rx, (-p.y() - c.y()) / ry};
    const qreal start{angle({1, 0}, u)};
    qreal sweepAngle{angle(u, v)};
    if (!sweep && sweepAngle > 0) {
        sweepAngle -= 2 * M_PI;
    } else if (sweep && sweepAngle < 0) {
        sweepAngle += 2 * M_PI;
    }
    const auto pieces{static_cast<qint32>(std::ceil((std::abs(sweepAngle) / (M_PI / 2)) - 1e-9))};
    const qreal step{sweepAngle / pieces};
    const qreal k{4.0 / 3.0 * std::tan(step / 4)};
    const auto at{[&](qreal theta) {
        const QPointF e{rx * std::cos(theta), ry * std::sin(theta)};
        return QPointF{
            (cosPhi * e.x()) - (sinPhi * e.y()) + center.x(),
            (sinPhi * e.x()) + (cosPhi * e.y()) + center.y()
        };
    }};
    const auto tangent{[&](qreal theta) {
        const QPointF e{-rx * std::sin(theta), ry * std::cos(theta)};
        return QPointF{(cosPhi * e.x()) - (sinPhi * e.y()), (sinPhi * e.x()) + (cosPhi * e.y())};
    }};
    QList<PathCommand> curves;
    for (qint32 piece{0}; piece < pieces; ++piece) {
        const qreal a{start + (piece * step)};
        const qreal b{a + step};
        const QPointF end{piece == pieces - 1 ? to : at(b)};
        curves.emplace_back(
            PathCommand{.points = {at(a) + (k * tangent(a)), end - (k * tangent(b)), end}, .type = u'C'}
        );
    }
    return curves;
}

void add(Reading &reading, PathCommand command)
{
    if (!command.points.isEmpty()) {
        reading.current = command.points.constLast();
    }
    reading.controlOf = command.type == u'C' || command.type == u'Q' ? command.type : char16_t{0};
    if (reading.controlOf != 0) {
        reading.control = command.points.at(command.points.size() - 2);
    }
    reading.path.emplace_back(std::move(command));
}

// What reading one command's numbers needs.
struct Step {
    // Where relative coordinates start (the current point), else the origin.
    QPointF origin;
    // The last control point reflected, for S and T.
    QPointF reflected;
    char16_t type{u'M'};
    bool relative{false};
};

bool readLine(Scanner &scanner, Reading &reading, const Step &step)
{
    const auto p{scanner.point(step.origin)};
    if (!p) {
        return false;
    }
    if (step.type == u'M') {
        reading.subpathStart = *p;
    }
    add(reading, {.points = {*p}, .type = step.type});
    return true;
}

bool readAxis(Scanner &scanner, Reading &reading, const Step &step)
{
    const auto n{scanner.number()};
    if (!n) {
        return false;
    }
    const QPointF current{reading.current};
    const qreal base{step.relative ? (step.type == u'H' ? current.x() : current.y()) : 0};
    const QPointF p{step.type == u'H' ? QPointF{base + *n, current.y()} : QPointF{current.x(), base + *n}};
    add(reading, {.points = {p}, .type = u'L'});
    return true;
}

// `count` points read, after `first` (a reflected control) when given.
bool readCurve(
    Scanner &scanner,
    Reading &reading,
    const Step &step,
    qint32 count,
    std::optional<QPointF> first,
    char16_t type
)
{
    QList<QPointF> points;
    if (first) {
        points.emplace_back(*first);
    }
    for (qint32 i{0}; i < count; ++i) {
        const auto p{scanner.point(step.origin)};
        if (!p) {
            return false;
        }
        points.emplace_back(*p);
    }
    add(reading, {.points = std::move(points), .type = type});
    return true;
}

bool readArc(Scanner &scanner, Reading &reading, const Step &step)
{
    const auto rx{scanner.number()};
    const auto ry{rx ? scanner.number() : std::nullopt};
    const auto rotation{ry ? scanner.number() : std::nullopt};
    const auto large{rotation ? scanner.flag() : std::nullopt};
    const auto sweep{large ? scanner.flag() : std::nullopt};
    const auto p{sweep ? scanner.point(step.origin) : std::nullopt};
    if (!p) {
        return false;
    }
    for (PathCommand &curve : arcCurves(reading.current, *p, {*rx, *ry}, *rotation, *large, *sweep)) {
        add(reading, std::move(curve));
    }
    return true;
}

// One set of `letter`'s numbers read and added; false when there was none.
bool readOne(Scanner &scanner, Reading &reading, QChar letter)
{
    const bool relative{letter.isLower()};
    const QPointF current{reading.current};
    const Step step{
        .origin = relative ? current : QPointF{},
        .reflected = reading.controlOf != 0 ? (2 * current) - reading.control : current,
        .type = letter.toUpper().unicode(),
        .relative = relative,
    };
    switch (step.type) {
    case u'M':
    case u'L':
        return readLine(scanner, reading, step);
    case u'H':
    case u'V':
        return readAxis(scanner, reading, step);
    case u'C':
        return readCurve(scanner, reading, step, 3, std::nullopt, u'C');
    case u'S':
        return readCurve(scanner, reading, step, 2, reading.controlOf == u'C' ? step.reflected : current, u'C');
    case u'Q':
        return readCurve(scanner, reading, step, 2, std::nullopt, u'Q');
    case u'T':
        return readCurve(scanner, reading, step, 1, reading.controlOf == u'Q' ? step.reflected : current, u'Q');
    case u'A':
        return readArc(scanner, reading, step);
    default:
        return false;
    }
}

QPointF lerp(QPointF a, QPointF b, qreal t)
{
    return a + ((b - a) * t);
}

// The point at `t` of the segment `command` draws from `start`.
QPointF pointAt(const PathCommand &command, QPointF start, qreal t)
{
    const QList<QPointF> &p{command.points};
    if (command.type == u'C') {
        const QPointF ab{lerp(start, p.at(0), t)};
        const QPointF bc{lerp(p.at(0), p.at(1), t)};
        const QPointF cd{lerp(p.at(1), p.at(2), t)};
        return lerp(lerp(ab, bc, t), lerp(bc, cd, t), t);
    }
    if (command.type == u'Q') {
        return lerp(lerp(start, p.at(0), t), lerp(p.at(0), p.at(1), t), t);
    }
    return lerp(start, p.isEmpty() ? start : p.constLast(), t);
}

QList<qreal> numbersIn(QStringView value)
{
    Scanner scanner{.text = value};
    QList<qreal> numbers;
    while (const auto n{scanner.number()}) {
        numbers.emplace_back(*n);
    }
    return numbers;
}

QPainterPath polyline(const QString &points, bool closed)
{
    const QList<qreal> n{numbersIn(points)};
    QPainterPath path;
    for (qsizetype i{0}; i + 1 < n.size(); i += 2) {
        if (i == 0) {
            path.moveTo(n.at(i), n.at(i + 1));
        } else {
            path.lineTo(n.at(i), n.at(i + 1));
        }
    }
    if (closed) {
        path.closeSubpath();
    }
    return path;
}

} // namespace

Path parsePath(QStringView d)
{
    Scanner scanner{.text = d};
    Reading reading;
    QChar letter;
    while (true) {
        scanner.skip();
        if (scanner.at >= d.size()) {
            break;
        }
        const QChar next{d.at(scanner.at)};
        if (next.isLetter()) {
            letter = next;
            ++scanner.at;
            if (letter.toUpper() == u'Z') {
                add(reading, {.points = {}, .type = u'Z'});
                reading.current = reading.subpathStart;
                continue;
            }
        } else if (letter.isNull()) {
            break;
        }
        if (!readOne(scanner, reading, letter)) {
            break;
        }
        // Numbers after a moveto are lines.
        if (letter == u'M' || letter == u'm') {
            letter = letter == u'M' ? QChar{u'L'} : QChar{u'l'};
        }
    }
    return std::move(reading.path);
}

QString pathText(const Path &path, qint32 decimals)
{
    QStringList parts;
    for (const PathCommand &command : path) {
        QString part{QChar{command.type}};
        for (const QPointF &point : command.points) {
            part += u"%1 %2 "_s.arg(number(point.x(), decimals), number(point.y(), decimals));
        }
        parts.emplace_back(part.trimmed());
    }
    return parts.join(u' ');
}

QPainterPath painterPath(const Path &path)
{
    QPainterPath painted;
    for (const PathCommand &command : path) {
        const QList<QPointF> &p{command.points};
        switch (command.type) {
        case u'M':
            painted.moveTo(p.at(0));
            break;
        case u'L':
            painted.lineTo(p.at(0));
            break;
        case u'C':
            painted.cubicTo(p.at(0), p.at(1), p.at(2));
            break;
        case u'Q':
            painted.quadTo(p.at(0), p.at(1));
            break;
        default:
            painted.closeSubpath();
            break;
        }
    }
    return painted;
}

Path pathOf(const QPainterPath &path)
{
    Path commands;
    QPointF subpathStart;
    for (qint32 i{0}; i < path.elementCount(); ++i) {
        const QPainterPath::Element element{path.elementAt(i)};
        const QPointF point{element.x, element.y};
        if (element.isMoveTo()) {
            subpathStart = point;
            commands.emplace_back(PathCommand{.points = {point}, .type = u'M'});
        } else if (element.isLineTo()) {
            const bool closing{
                point == subpathStart && (i + 1 == path.elementCount() || path.elementAt(i + 1).isMoveTo())
            };
            commands.emplace_back(
                closing ? PathCommand{.points = {}, .type = u'Z'} : PathCommand{.points = {point}, .type = u'L'}
            );
        } else if (element.isCurveTo() && i + 2 < path.elementCount()) {
            const QPainterPath::Element b{path.elementAt(i + 1)};
            const QPainterPath::Element c{path.elementAt(i + 2)};
            commands.emplace_back(PathCommand{.points = {point, {b.x, b.y}, {c.x, c.y}}, .type = u'C'});
            i += 2;
        }
    }
    return commands;
}

std::optional<QPainterPath> shapePath(const QString &text, const Element &element)
{
    const auto value{[&](const QString &name) { return lengthOf(attributeValue(text, element, name)); }};
    QPainterPath path;
    if (element.name == u"path"_s) {
        return painterPath(parsePath(attributeValue(text, element, u"d"_s)));
    }
    if (element.name == u"rect"_s) {
        const QRectF rect{value(u"x"_s), value(u"y"_s), value(u"width"_s), value(u"height"_s)};
        const bool hasRx{element.attribute(u"rx"_s) != nullptr};
        const bool hasRy{element.attribute(u"ry"_s) != nullptr};
        const qreal rx{hasRx ? value(u"rx"_s) : hasRy ? value(u"ry"_s) : 0};
        const qreal ry{hasRy ? value(u"ry"_s) : rx};
        if (rx > 0 || ry > 0) {
            path.addRoundedRect(rect, std::min(rx, rect.width() / 2), std::min(ry, rect.height() / 2));
        } else {
            path.addRect(rect);
        }
        return path;
    }
    if (element.name == u"circle"_s) {
        path.addEllipse(QPointF{value(u"cx"_s), value(u"cy"_s)}, value(u"r"_s), value(u"r"_s));
        return path;
    }
    if (element.name == u"ellipse"_s) {
        path.addEllipse(QPointF{value(u"cx"_s), value(u"cy"_s)}, value(u"rx"_s), value(u"ry"_s));
        return path;
    }
    if (element.name == u"line"_s) {
        path.moveTo(value(u"x1"_s), value(u"y1"_s));
        path.lineTo(value(u"x2"_s), value(u"y2"_s));
        return path;
    }
    if (element.name == u"polyline"_s || element.name == u"polygon"_s) {
        return polyline(attributeValue(text, element, u"points"_s), element.name == u"polygon"_s);
    }
    return std::nullopt;
}

Path transformed(Path path, const QTransform &matrix)
{
    for (PathCommand &command : path) {
        std::ranges::transform(command.points, command.points.begin(), [&matrix](QPointF p) { return matrix.map(p); });
    }
    return path;
}

QPointF startOf(const Path &path, qint32 command)
{
    QPointF current;
    QPointF subpathStart;
    for (qint32 i{0}; i < command && i < path.size(); ++i) {
        const PathCommand &c{path.at(i)};
        if (c.type == u'Z') {
            current = subpathStart;
            continue;
        }
        current = c.points.constLast();
        if (c.type == u'M') {
            subpathStart = current;
        }
    }
    return current;
}

QList<PathNode> nodes(const Path &path)
{
    QList<PathNode> found;
    for (qint32 c{0}; c < path.size(); ++c) {
        const PathCommand &command{path.at(c)};
        for (qint32 i{0}; i < command.points.size(); ++i) {
            found.emplace_back(
                PathNode{
                    .point = command.points.at(i),
                    .command = c,
                    .index = i,
                    .anchor = i == command.points.size() - 1,
                }
            );
        }
    }
    return found;
}

Path moveNode(Path path, qint32 command, qint32 index, QPointF to)
{
    if (command < 0 || command >= path.size() || index < 0 || index >= path.at(command).points.size()) {
        return path;
    }
    QList<QPointF> &points{path[command].points};
    const QPointF delta{to - points.at(index)};
    points[index] = to;
    if (index != points.size() - 1) {
        return path;
    }
    // An anchor: the controls on either side follow it.
    if (path.at(command).type == u'C') {
        points[1] += delta;
    }
    if (command + 1 < path.size() && path.at(command + 1).type == u'C') {
        path[command + 1].points[0] += delta;
    }
    return path;
}

Path removeNode(Path path, qint32 command)
{
    if (command < 0 || command >= path.size() || path.at(command).type == u'Z') {
        return path;
    }
    const bool hasNext{
        command + 1 < path.size() && path.at(command + 1).type != u'Z' && path.at(command + 1).type != u'M'
    };
    if (path.at(command).type == u'M') {
        if (hasNext) {
            path[command + 1].points = {path.at(command + 1).points.constLast()};
            path[command + 1].type = u'M';
        }
        path.removeAt(command);
        return path;
    }
    if (hasNext && path.at(command).type == u'C' && path.at(command + 1).type == u'C') {
        path[command + 1].points[0] = path.at(command).points.at(0);
    }
    path.removeAt(command);
    return path;
}

SegmentHit nearestSegment(const Path &path, QPointF point)
{
    constexpr qint32 steps{32};
    SegmentHit best{.t = 0, .distance = std::numeric_limits<qreal>::max(), .command = -1};
    for (qint32 c{0}; c < path.size(); ++c) {
        const PathCommand &command{path.at(c)};
        if (command.type == u'M' || command.type == u'Z') {
            continue;
        }
        const QPointF start{startOf(path, c)};
        for (qint32 step{0}; step <= steps; ++step) {
            const qreal t{static_cast<qreal>(step) / steps};
            const qreal distance{QLineF{pointAt(command, start, t), point}.length()};
            if (distance < best.distance) {
                best = {.t = t, .distance = distance, .command = c};
            }
        }
    }
    return best;
}

Path splitSegment(Path path, qint32 command, qreal t)
{
    if (command < 0 || command >= path.size()) {
        return path;
    }
    const PathCommand segment{path.at(command)};
    const QPointF start{startOf(path, command)};
    if (segment.type == u'L') {
        path.insert(command, {.points = {lerp(start, segment.points.at(0), t)}, .type = u'L'});
        return path;
    }
    if (segment.type == u'C') {
        const QList<QPointF> &p{segment.points};
        const QPointF ab{lerp(start, p.at(0), t)};
        const QPointF bc{lerp(p.at(0), p.at(1), t)};
        const QPointF cd{lerp(p.at(1), p.at(2), t)};
        const QPointF abc{lerp(ab, bc, t)};
        const QPointF bcd{lerp(bc, cd, t)};
        const QPointF middle{lerp(abc, bcd, t)};
        path[command] = {.points = {bcd, cd, p.at(2)}, .type = u'C'};
        path.insert(command, {.points = {ab, abc, middle}, .type = u'C'});
        return path;
    }
    if (segment.type == u'Q') {
        const QList<QPointF> &p{segment.points};
        const QPointF a{lerp(start, p.at(0), t)};
        const QPointF b{lerp(p.at(0), p.at(1), t)};
        const QPointF middle{lerp(a, b, t)};
        path[command] = {.points = {b, p.at(1)}, .type = u'Q'};
        path.insert(command, {.points = {a, middle}, .type = u'Q'});
    }
    return path;
}

qreal lengthOf(QStringView value)
{
    Scanner scanner{.text = value};
    return scanner.number().value_or(0);
}

} // namespace svg
