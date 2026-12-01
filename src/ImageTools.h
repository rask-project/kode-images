#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QList>
#include <QMargins>
#include <QPointF>
#include <QRect>
#include <QString>

#include <expected>

// The editor's other tools, apart from Kode (the tests' reach): trimming,
// padding, hiding a part, sharpening, straightening, marking up, icons.
namespace images
{

// A mark drawn over an image, in its pixels.
struct Mark {
    enum class Kind : quint8 { Arrow, Box, Ellipse, Highlight, Text };

    QString text;
    QPointF from;
    QPointF to;
    QColor color;
    // A line's width; a text's height.
    qreal size{4};
    Kind kind{Kind::Arrow};
};

// Without the border around what it shows: transparent, or of its corner's color.
[[nodiscard]] QImage trimmed(const QImage &image);
// With `margins` of `color` around it.
[[nodiscard]] QImage padded(const QImage &image, const QMargins &margins, const QColor &color);
// `area` made unreadable: in large blocks of its colors, or filled black.
[[nodiscard]] QImage redacted(const QImage &image, const QRect &area, bool pixelate);
[[nodiscard]] QImage inverted(const QImage &image);
// Edges brought out (an unsharp mask), `amount` 0 to 1.
[[nodiscard]] QImage sharpened(const QImage &image, qreal amount);
// Turned by `degrees` (clockwise), cut to the largest part with no empty corners.
[[nodiscard]] QImage straightened(const QImage &image, qreal degrees);
// The largest upright rectangle inside `size` turned by `degrees`, centered.
[[nodiscard]] QRectF straightenedArea(const QSizeF &size, qreal degrees);
[[nodiscard]] QImage annotated(const QImage &image, const QList<Mark> &marks);

// An icon file from it (made square, transparent around): macOS's .icns, Windows' .ico (a favicon).
[[nodiscard]] QByteArray icns(const QImage &image);
[[nodiscard]] QByteArray ico(const QImage &image);

// How an image is written out: its format ("png"; "icns", "ico": icon files), a scale, a lossy one's quality.
struct Output {
    QByteArray format;
    qreal scale{1};
    qint32 quality{92};
};

[[nodiscard]] std::expected<QByteArray, QString> written(const QImage &image, const Output &output);

// It carries EXIF or XMP (a camera, a place) that saving leaves out.
[[nodiscard]] bool hasMetadata(const QByteArray &bytes);

} // namespace images
