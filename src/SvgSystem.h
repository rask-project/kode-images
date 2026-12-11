#pragma once

#include <QByteArray>
#include <QImage>
#include <QRectF>

// An SVG drawn by macOS (NSImage's SVG support: CSS, filters): `area` of it drawn `size` large, at `ratio` pixels a
// point. Null when the system cannot read it.
[[nodiscard]] QImage drawnBySystem(const QByteArray &svg, QSizeF size, QRectF area, qreal ratio);
