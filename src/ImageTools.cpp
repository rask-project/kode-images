#include "ImageTools.h"

#include "ImageOps.h"

#include <QBuffer>
#include <QPainter>
#include <QPainterPath>
#include <QDataStream>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

namespace images
{

namespace
{

// How far a color may be from the border's and still be border (each channel).
constexpr qint32 borderTolerance{8};

bool sameColor(QRgb a, QRgb b)
{
    return std::abs(qRed(a) - qRed(b)) <= borderTolerance && std::abs(qGreen(a) - qGreen(b)) <= borderTolerance &&
           std::abs(qBlue(a) - qBlue(b)) <= borderTolerance && std::abs(qAlpha(a) - qAlpha(b)) <= borderTolerance;
}

// Square, transparent around, at most `side`.
QImage square(const QImage &image)
{
    const qint32 side{std::max(image.width(), image.height())};
    QImage made{side, side, QImage::Format_ARGB32_Premultiplied};
    made.fill(Qt::transparent);
    QPainter painter{&made};
    painter.drawImage((side - image.width()) / 2, (side - image.height()) / 2, image);
    return made;
}

QByteArray png(const QImage &image, qint32 side)
{
    QByteArray bytes;
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::WriteOnly);
    image.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(&buffer, "png");
    return bytes;
}

void drawArrow(QPainter &painter, const Mark &mark)
{
    const QLineF line{mark.from, mark.to};
    const qreal head{std::max(mark.size * 4, 12.0)};
    painter.setPen(QPen{mark.color, mark.size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
    if (line.length() <= head) {
        painter.drawLine(line);
        return;
    }
    QLineF shaft{line};
    shaft.setLength(line.length() - (head * 0.6));
    painter.drawLine(shaft);
    const qreal angle{std::atan2(line.dy(), line.dx())};
    constexpr qreal spread{std::numbers::pi / 7};
    QPainterPath tip;
    tip.moveTo(mark.to);
    tip.lineTo(mark.to - (QPointF{std::cos(angle - spread), std::sin(angle - spread)} * head));
    tip.lineTo(mark.to - (QPointF{std::cos(angle + spread), std::sin(angle + spread)} * head));
    tip.closeSubpath();
    painter.setPen(Qt::NoPen);
    painter.setBrush(mark.color);
    painter.drawPath(tip);
    painter.setBrush(Qt::NoBrush);
}

void draw(QPainter &painter, const Mark &mark)
{
    const QRectF area{QRectF{mark.from, mark.to}.normalized()};
    switch (mark.kind) {
    case Mark::Kind::Arrow:
        drawArrow(painter, mark);
        break;
    case Mark::Kind::Box:
        painter.setPen(QPen{mark.color, mark.size, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin});
        painter.drawRect(area);
        break;
    case Mark::Kind::Ellipse:
        painter.setPen(QPen{mark.color, mark.size});
        painter.drawEllipse(area);
        break;
    case Mark::Kind::Highlight: {
        painter.save();
        painter.setCompositionMode(QPainter::CompositionMode_Multiply);
        QColor color{mark.color};
        color.setAlphaF(0.45F);
        painter.fillRect(area, color);
        painter.restore();
        break;
    }
    case Mark::Kind::Text: {
        QFont font;
        font.setPixelSize(std::max(4, static_cast<qint32>(mark.size)));
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(mark.color);
        painter.drawText(QRectF{mark.from, QSizeF{1e6, 1e6}}, Qt::AlignLeft | Qt::AlignTop, mark.text);
        break;
    }
    }
}

} // namespace

QImage trimmed(const QImage &image)
{
    if (image.isNull()) {
        return image;
    }
    const QImage pixels{image.convertToFormat(QImage::Format_ARGB32)};
    const QRgb border{pixels.pixel(0, 0)};
    const bool clear{qAlpha(border) == 0};
    const auto content{[&](qint32 x, qint32 y) {
        const QRgb pixel{pixels.pixel(x, y)};
        return clear ? qAlpha(pixel) > 0 : !sameColor(pixel, border);
    }};
    const auto rowHas{[&](qint32 y) {
        return std::ranges::any_of(std::views::iota(0, pixels.width()), [&](qint32 x) { return content(x, y); });
    }};
    const auto columnHas{[&](qint32 x, qint32 top, qint32 bottom) {
        return std::ranges::any_of(std::views::iota(top, bottom + 1), [&](qint32 y) { return content(x, y); });
    }};
    const auto rows{std::views::iota(0, pixels.height())};
    const auto top{std::ranges::find_if(rows, rowHas)};
    if (top == rows.end()) {
        return image;
    }
    const qint32 bottom{*std::ranges::find_if(rows | std::views::reverse, rowHas)};
    const auto columns{std::views::iota(0, pixels.width())};
    const qint32 left{*std::ranges::find_if(columns, [&](qint32 x) { return columnHas(x, *top, bottom); })};
    const qint32 right{
        *std::ranges::find_if(columns | std::views::reverse, [&](qint32 x) { return columnHas(x, *top, bottom); })
    };
    return image.copy(QRect{QPoint{left, *top}, QPoint{right, bottom}});
}

QImage padded(const QImage &image, const QMargins &margins, const QColor &color)
{
    const QSize size{image.size().grownBy(margins)};
    if (size.isEmpty()) {
        return image;
    }
    QImage made{size, color.alpha() < 255 || image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32};
    made.fill(color);
    QPainter painter{&made};
    painter.drawImage(margins.left(), margins.top(), image);
    return made;
}

QImage redacted(const QImage &image, const QRect &area, bool pixelate)
{
    const QRect part{area.normalized().intersected(image.rect())};
    if (part.isEmpty()) {
        return image;
    }
    QImage made{image.convertToFormat(QImage::Format_ARGB32_Premultiplied)};
    QPainter painter{&made};
    if (!pixelate) {
        painter.fillRect(part, Qt::black);
        return made;
    }
    // Blocks of a sixteenth of the longer side, at least 8 pixels: too coarse to read back.
    const qint32 block{std::max(8, std::max(part.width(), part.height()) / 16)};
    const QSize small{std::max(1, part.width() / block), std::max(1, part.height() / block)};
    const QImage blocks{image.copy(part).scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)};
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(part, blocks.scaled(part.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation));
    return made;
}

QImage inverted(const QImage &image)
{
    QImage made{image.convertToFormat(QImage::Format_ARGB32)};
    made.invertPixels(QImage::InvertRgb);
    return made;
}

QImage sharpened(const QImage &image, qreal amount)
{
    const QImage source{image.convertToFormat(QImage::Format_ARGB32)};
    if (source.width() < 3 || source.height() < 3 || amount <= 0) {
        return source;
    }
    // A pixel pushed away from its neighbours' mean: center (1 + 4k), each side -k.
    const qreal k{std::clamp(amount, 0.0, 1.0)};
    QImage made{source};
    const auto channel{[k](qint32 center, qint32 sides) {
        return std::clamp(static_cast<qint32>(std::lround((center * (1 + (4 * k))) - (sides * k))), 0, 255);
    }};
    for (qint32 y{1}; y + 1 < source.height(); ++y) {
        for (qint32 x{1}; x + 1 < source.width(); ++x) {
            const QRgb c{source.pixel(x, y)};
            const std::array<QRgb, 4> around{source.pixel(x - 1, y), source.pixel(x + 1, y), source.pixel(x, y - 1), source.pixel(x, y + 1)};
            const auto sum{[&around](qint32 (*part)(QRgb)) {
                return std::ranges::fold_left(around | std::views::transform(part), 0, std::plus{});
            }};
            made.setPixel(x, y, qRgba(channel(qRed(c), sum(qRed)), channel(qGreen(c), sum(qGreen)), channel(qBlue(c), sum(qBlue)), qAlpha(c)));
        }
    }
    return made;
}

QRectF straightenedArea(const QSizeF &size, qreal degrees)
{
    const qreal angle{std::abs(degrees) * std::numbers::pi / 180};
    const qreal sinA{std::sin(angle)};
    const qreal cosA{std::cos(angle)};
    const qreal w{size.width()};
    const qreal h{size.height()};
    if (sinA < 1e-9) {
        return {QPointF{}, size};
    }
    const qreal longSide{std::max(w, h)};
    const qreal shortSide{std::min(w, h)};
    QSizeF inner;
    if (shortSide <= 2 * sinA * cosA * longSide || std::abs(sinA - cosA) < 1e-10) {
        const qreal x{0.5 * shortSide};
        inner = w >= h ? QSizeF{x / sinA, x / cosA} : QSizeF{x / cosA, x / sinA};
    } else {
        const qreal cos2A{(cosA * cosA) - (sinA * sinA)};
        inner = {((w * cosA) - (h * sinA)) / cos2A, ((h * cosA) - (w * sinA)) / cos2A};
    }
    return {QPointF{(w - inner.width()) / 2, (h - inner.height()) / 2}, inner};
}

QImage straightened(const QImage &image, qreal degrees)
{
    if (std::abs(degrees) < 0.01 || image.isNull()) {
        return image;
    }
    const QImage turned{image.convertToFormat(QImage::Format_ARGB32_Premultiplied)
                            .transformed(QTransform{}.rotate(degrees), Qt::SmoothTransformation)};
    const QRectF inner{straightenedArea(QSizeF{image.size()}, degrees)};
    const QPointF offset{(turned.width() - image.width()) / 2.0, (turned.height() - image.height()) / 2.0};
    return turned.copy(inner.translated(offset).toAlignedRect().adjusted(1, 1, -1, -1));
}

QImage annotated(const QImage &image, const QList<Mark> &marks)
{
    QImage made{image.convertToFormat(QImage::Format_ARGB32_Premultiplied)};
    QPainter painter{&made};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    for (const Mark &mark : marks) {
        draw(painter, mark);
    }
    return made;
}

QByteArray icns(const QImage &image)
{
    // Each size as PNG, under the types macOS reads PNG from (iconutil's).
    static const std::array<std::pair<QByteArrayView, qint32>, 10> types{{
        {"icp4", 16},
        {"icp5", 32},
        {"ic11", 32},
        {"ic12", 64},
        {"ic07", 128},
        {"ic13", 256},
        {"ic08", 256},
        {"ic14", 512},
        {"ic09", 512},
        {"ic10", 1024},
    }};
    const QImage source{square(image)};
    QByteArray entries;
    QDataStream entry{&entries, QIODevice::WriteOnly};
    for (const auto &[type, side] : types) {
        const QByteArray data{png(source, side)};
        entry.writeRawData(type.data(), static_cast<qint32>(type.size()));
        entry << static_cast<quint32>(8 + data.size());
        entry.writeRawData(data.constData(), static_cast<qint32>(data.size()));
    }
    QByteArray file;
    QDataStream out{&file, QIODevice::WriteOnly};
    out.writeRawData("icns", 4);
    out << static_cast<quint32>(8 + entries.size());
    out.writeRawData(entries.constData(), static_cast<qint32>(entries.size()));
    return file;
}

QByteArray ico(const QImage &image)
{
    static const std::array<qint32, 7> sides{16, 24, 32, 48, 64, 128, 256};
    const QImage source{square(image)};
    QList<QByteArray> images;
    std::ranges::transform(sides, std::back_inserter(images), [&source](qint32 side) { return png(source, side); });
    QByteArray file;
    QDataStream out{&file, QIODevice::WriteOnly};
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16{0} << quint16{1} << static_cast<quint16>(sides.size());
    auto offset{static_cast<quint32>(6 + (16 * sides.size()))};
    for (qsizetype index{0}; index < images.size(); ++index) {
        // 256 is written as 0.
        const auto side{static_cast<quint8>(sides.at(static_cast<std::size_t>(index)) % 256)};
        const auto size{static_cast<quint32>(images.at(index).size())};
        out << side << side << quint8{0} << quint8{0} << quint16{1} << quint16{32} << size << offset;
        offset += size;
    }
    for (const QByteArray &data : images) {
        out.writeRawData(data.constData(), static_cast<qint32>(data.size()));
    }
    return file;
}

std::expected<QByteArray, QString> written(const QImage &image, const Output &output)
{
    const QImage scaled{
        qFuzzyCompare(output.scale, 1.0)
            ? image
            : image.scaled((QSizeF{image.size()} * output.scale).toSize().expandedTo(QSize{1, 1}), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
    };
    if (output.format == "icns") {
        return icns(scaled);
    }
    if (output.format == "ico") {
        return ico(scaled);
    }
    return encode(scaled, output.format, output.quality);
}

bool hasMetadata(const QByteArray &bytes)
{
    // Where cameras put it: near the start.
    const QByteArrayView head{QByteArrayView{bytes}.first(std::min<qsizetype>(bytes.size(), qsizetype{256} * 1024))};
    return head.contains(QByteArrayView{"Exif\0\0", 6}) || head.contains("http://ns.adobe.com/xap/1.0/");
}

} // namespace images
