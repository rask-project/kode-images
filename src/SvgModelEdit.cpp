#include "SvgModel.h"

#include "SvgEdit.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QLineF>
#include <QMimeData>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace
{

// How far a copy lands from its original, in the image.
constexpr qreal duplicateOffset{10};
const QString svgMime{u"image/svg+xml"_s};

// The three lines of an area across one axis: its start, middle and end.
std::array<qreal, 3> linesOf(const QRectF &area, bool horizontal)
{
    return horizontal ? std::array<qreal, 3>{area.left(), area.center().x(), area.right()}
                      : std::array<qreal, 3>{area.top(), area.center().y(), area.bottom()};
}

// The nearest of `candidates` to one of `lines` within `reach`: the shift, and the candidates then met.
std::pair<qreal, QVariantList> snapped(const std::array<qreal, 3> &lines, const QList<qreal> &candidates, qreal reach)
{
    qreal best{reach + 1};
    for (const qreal line : lines) {
        for (const qreal candidate : candidates) {
            if (std::abs(candidate - line) < std::abs(best)) {
                best = candidate - line;
            }
        }
    }
    if (std::abs(best) > reach) {
        return {0, {}};
    }
    QVariantList met;
    for (const qreal line : lines) {
        for (const qreal candidate : candidates) {
            if (std::abs(candidate - (line + best)) < 0.01 && !met.contains(candidate)) {
                met.append(candidate);
            }
        }
    }
    return {best, met};
}

QVariantMap gap(QPointF from, QPointF to, qreal unitsPerPixel)
{
    return {
        {u"x1"_s, from.x()},
        {u"y1"_s, from.y()},
        {u"x2"_s, to.x()},
        {u"y2"_s, to.y()},
        {u"length"_s, QLineF{from, to}.length() * unitsPerPixel},
    };
}

} // namespace

QList<svg::TextEdit> SvgModel::transformEdits(const QTransform &matrix) const
{
    QList<svg::TextEdit> edits;
    for (const qint32 index : chosen()) {
        const QTransform toImage{parentToImage(index)};
        const QTransform inParent{toImage * matrix * toImage.inverted()};
        edits.emplace_back(svg::transform(m_text, m_source.elements.at(index), inParent));
    }
    return edits;
}

void SvgModel::moveSelected(QPointF by)
{
    if (!by.isNull()) {
        apply(transformEdits(QTransform::fromTranslate(by.x(), by.y())));
    }
}

void SvgModel::removeSelected()
{
    const QList<qint32> going{chosen()};
    if (going.isEmpty()) {
        return;
    }
    const QList<svg::TextEdit> edits{svg::removeAll(m_text, m_source, going)};
    qint32 parent{m_source.elements.at(selected()).parent};
    while (parent >= 0 && !m_source.elements.at(parent).selectable()) {
        parent = m_source.elements.at(parent).parent;
    }
    const QList<qint64> next{
        parent >= 0 ? QList<qint64>{svg::mapped(edits, m_source.elements.at(parent).start)} : QList<qint64>{}
    };
    apply(edits, next, false);
}

void SvgModel::duplicate()
{
    const QList<qint32> copied{chosen()};
    QList<QPointF> offsets;
    for (const qint32 index : copied) {
        const QTransform back{parentToImage(index).inverted()};
        offsets.emplace_back(back.map(QPointF{duplicateOffset, duplicateOffset}) - back.map(QPointF{}));
    }
    if (!copied.isEmpty()) {
        applyChange(svg::duplicate(m_text, m_source, copied, offsets));
    }
}

void SvgModel::copy()
{
    const QList<qint32> copied{chosen()};
    if (copied.isEmpty()) {
        return;
    }
    const QRectF box{m_renderer.viewBoxF()};
    const QString viewBox{
        u"%1 %2 %3 %4"_s
            .arg(svg::number(box.x()), svg::number(box.y()), svg::number(box.width()), svg::number(box.height()))
    };
    const QString fragment{svg::fragment(m_text, m_source, copied, viewBox)};
    auto data{std::make_unique<QMimeData>()};
    data->setData(svgMime, fragment.toUtf8());
    data->setText(fragment);
    QGuiApplication::clipboard()->setMimeData(data.release());
}

void SvgModel::cut()
{
    copy();
    removeSelected();
}

void SvgModel::paste()
{
    const QMimeData *const data{QGuiApplication::clipboard()->mimeData()};
    if (data == nullptr) {
        return;
    }
    const QString pasted{data->hasFormat(svgMime) ? QString::fromUtf8(data->data(svgMime)) : data->text()};
    if (pasted.trimmed().isEmpty()) {
        return;
    }
    const auto change{svg::paste(m_text, m_source, selected(), pasted)};
    if (!change) {
        emit failed(change.error());
        return;
    }
    applyChange(*change);
}

void SvgModel::reorder(qint32 step)
{
    QList<qint32> moving{chosen()};
    if (moving.isEmpty()) {
        return;
    }
    // Those nearest where they go first, so none passes another.
    if (step > 0) {
        std::ranges::reverse(moving);
    }
    QString text{m_text};
    svg::Source source{m_source};
    QList<qint64> starts;
    std::ranges::transform(moving, std::back_inserter(starts), [this](qint32 index) {
        return m_source.elements.at(index).start;
    });
    for (qsizetype i{0}; i < starts.size(); ++i) {
        const svg::Change change{svg::reorder(text, source, svg::elementStartingAt(source, starts.at(i)), step)};
        if (change.edits.isEmpty()) {
            continue;
        }
        for (qsizetype j{0}; j < starts.size(); ++j) {
            starts[j] = j == i ? change.chosen.constFirst() : svg::mapped(change.edits, starts.at(j));
        }
        text = svg::applied(text, change.edits);
        auto parsed{svg::parse(text)};
        if (!parsed) {
            return;
        }
        source = std::move(*parsed);
    }
    applyText(text, starts, false);
}

void SvgModel::moveLayer(qint32 index, qint32 target, bool after)
{
    if (element(index) != nullptr && element(target) != nullptr) {
        applyChange(svg::moveTo(m_text, m_source, index, target, after));
    }
}

void SvgModel::group()
{
    if (canGroup()) {
        applyChange(svg::group(m_text, m_source, m_selection));
    }
}

void SvgModel::ungroup()
{
    if (canUngroup()) {
        applyChange(svg::ungroup(m_text, m_source, selected()));
    }
}

void SvgModel::flip(bool horizontally)
{
    const QPointF center{selectionBounds().center()};
    const QTransform matrix{
        QTransform::fromTranslate(-center.x(), -center.y()) *
        QTransform::fromScale(horizontally ? -1 : 1, horizontally ? 1 : -1) *
        QTransform::fromTranslate(center.x(), center.y())
    };
    apply(transformEdits(matrix));
}

void SvgModel::align(const QString &edge)
{
    const QList<qint32> moving{chosen()};
    if (moving.isEmpty()) {
        return;
    }
    const QRectF reference{moving.size() == 1 ? QRectF{QPointF{}, m_size} : selectionBounds()};
    QList<svg::TextEdit> edits;
    for (const qint32 index : moving) {
        const QRectF area{areaOf(index)};
        QPointF by;
        if (edge == u"left"_s) {
            by.setX(reference.left() - area.left());
        } else if (edge == u"center"_s) {
            by.setX(reference.center().x() - area.center().x());
        } else if (edge == u"right"_s) {
            by.setX(reference.right() - area.right());
        } else if (edge == u"top"_s) {
            by.setY(reference.top() - area.top());
        } else if (edge == u"middle"_s) {
            by.setY(reference.center().y() - area.center().y());
        } else if (edge == u"bottom"_s) {
            by.setY(reference.bottom() - area.bottom());
        }
        if (by.isNull()) {
            continue;
        }
        const QTransform toImage{parentToImage(index)};
        edits.emplace_back(
            svg::transform(
                m_text,
                m_source.elements.at(index),
                toImage * QTransform::fromTranslate(by.x(), by.y()) * toImage.inverted()
            )
        );
    }
    apply(edits);
}

void SvgModel::distribute(bool horizontally)
{
    QList<qint32> moving{chosen()};
    if (moving.size() < 3) {
        return;
    }
    const auto start{[&](qint32 index) { return horizontally ? areaOf(index).left() : areaOf(index).top(); }};
    const auto extent{[&](qint32 index) { return horizontally ? areaOf(index).width() : areaOf(index).height(); }};
    std::ranges::sort(moving, {}, start);
    const qreal first{start(moving.constFirst())};
    const qreal end{start(moving.constLast()) + extent(moving.constLast())};
    qreal total{0};
    for (const qint32 index : moving) {
        total += extent(index);
    }
    const qreal space{(end - first - total) / static_cast<qreal>(moving.size() - 1)};
    QList<svg::TextEdit> edits;
    qreal at{first};
    for (const qint32 index : moving) {
        const qreal shift{at - start(index)};
        at += extent(index) + space;
        if (std::abs(shift) < 1e-6) {
            continue;
        }
        const QTransform toImage{parentToImage(index)};
        const QTransform by{horizontally ? QTransform::fromTranslate(shift, 0) : QTransform::fromTranslate(0, shift)};
        edits.emplace_back(svg::transform(m_text, m_source.elements.at(index), toImage * by * toImage.inverted()));
    }
    apply(edits);
}

QRectF SvgModel::boundsInUnits() const
{
    const QRectF bounds{selectionBounds()};
    if (bounds.isNull() || m_size.isEmpty()) {
        return {};
    }
    return QRectF{inViewBox(bounds.topLeft()), inViewBox(bounds.bottomRight())};
}

void SvgModel::setBoundsInUnits(QRectF bounds)
{
    const QRectF now{selectionBounds()};
    if (now.isNull() || m_size.isEmpty() || bounds.width() < 0 || bounds.height() < 0) {
        return;
    }
    const QRectF box{m_renderer.viewBoxF()};
    const QTransform unitsToImage{
        QTransform::fromTranslate(-box.x(), -box.y()) *
        QTransform::fromScale(m_size.width() / box.width(), m_size.height() / box.height())
    };
    const QRectF wanted{unitsToImage.mapRect(bounds)};
    const qreal sx{now.width() > 1e-9 ? wanted.width() / now.width() : 1};
    const qreal sy{now.height() > 1e-9 ? wanted.height() / now.height() : 1};
    const QTransform matrix{
        QTransform::fromTranslate(-now.x(), -now.y()) * QTransform::fromScale(sx, sy) *
        QTransform::fromTranslate(wanted.x(), wanted.y())
    };
    apply(transformEdits(matrix));
}

void SvgModel::setLive(QPointF move, QPointF scale, QPointF anchor, qreal angle)
{
    const QTransform matrix{
        QTransform::fromTranslate(-anchor.x(), -anchor.y()) * QTransform::fromScale(scale.x(), scale.y()) *
        QTransform{}.rotate(angle) * QTransform::fromTranslate(anchor.x() + move.x(), anchor.y() + move.y())
    };
    m_live = matrix.isIdentity() ? QList<svg::TextEdit>{} : transformEdits(matrix);
    load();
    emit areasChanged();
}

void SvgModel::commitLive()
{
    const QList<svg::TextEdit> edits{std::exchange(m_live, {})};
    if (!apply(edits)) {
        load();
        emit areasChanged();
    }
}

void SvgModel::clearLive()
{
    if (m_live.isEmpty()) {
        return;
    }
    m_live.clear();
    load();
    emit areasChanged();
}

void SvgModel::beginSnapping()
{
    m_snapX = {0, m_size.width() / 2, m_size.width()};
    m_snapY = {0, m_size.height() / 2, m_size.height()};
    const QList<qint32> moving{chosen()};
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        const bool related{std::ranges::any_of(moving, [&](qint32 chosen) {
            return chosen == index || svg::holds(m_source, chosen, index) || svg::holds(m_source, index, chosen);
        })};
        if (!element.selectable() || element.name == u"g"_s || m_hidden.contains(index) || related) {
            continue;
        }
        const QRectF area{areaOf(index)};
        if (area.isNull()) {
            continue;
        }
        m_snapX.append({area.left(), area.center().x(), area.right()});
        m_snapY.append({area.top(), area.center().y(), area.bottom()});
    }
}

QVariantMap SvgModel::snap(QRectF area, qreal reach) const
{
    const auto [dx, xs]{snapped(linesOf(area, true), m_snapX, reach)};
    const auto [dy, ys]{snapped(linesOf(area, false), m_snapY, reach)};
    return {{u"dx"_s, dx}, {u"dy"_s, dy}, {u"xs"_s, xs}, {u"ys"_s, ys}};
}

QVariantList SvgModel::distances(qint32 index) const
{
    const QRectF a{selectionBounds()};
    const QRectF b{areaOf(index)};
    if (a.isNull() || b.isNull() || m_selection.contains(index) || m_size.isEmpty()) {
        return {};
    }
    const qreal units{m_renderer.viewBoxF().width() / m_size.width()};
    QVariantList gaps;
    // Inside the other: to each of its edges.
    if (b.contains(a)) {
        const QPointF c{a.center()};
        gaps.append(gap({a.left(), c.y()}, {b.left(), c.y()}, units));
        gaps.append(gap({a.right(), c.y()}, {b.right(), c.y()}, units));
        gaps.append(gap({c.x(), a.top()}, {c.x(), b.top()}, units));
        gaps.append(gap({c.x(), a.bottom()}, {c.x(), b.bottom()}, units));
        return gaps;
    }
    const qreal y{(std::max(a.top(), b.top()) + std::min(a.bottom(), b.bottom())) / 2};
    const qreal x{(std::max(a.left(), b.left()) + std::min(a.right(), b.right())) / 2};
    const qreal across{a.top() < b.bottom() && b.top() < a.bottom() ? y : a.center().y()};
    const qreal down{a.left() < b.right() && b.left() < a.right() ? x : a.center().x()};
    if (b.left() >= a.right()) {
        gaps.append(gap({a.right(), across}, {b.left(), across}, units));
    } else if (b.right() <= a.left()) {
        gaps.append(gap({b.right(), across}, {a.left(), across}, units));
    }
    if (b.top() >= a.bottom()) {
        gaps.append(gap({down, a.bottom()}, {down, b.top()}, units));
    } else if (b.bottom() <= a.top()) {
        gaps.append(gap({down, b.bottom()}, {down, a.top()}, units));
    }
    return gaps;
}
