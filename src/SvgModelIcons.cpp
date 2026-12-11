#include "SvgModel.h"

#include "ImageOps.h"
#include "SvgEdit.h"
#include "SvgOptimize.h"

#include <Kode/Sdk/Files.h>

#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QPainter>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

// An ICNS holds sizes up to this one.
constexpr qint32 icnsSide{1024};
// Copied as PNG at twice its size: sharp on a Retina screen.
constexpr qreal copiedScale{2};

} // namespace

QImage SvgModel::image(qreal scale)
{
    if (!m_renderer.isValid() || m_size.isEmpty()) {
        return {};
    }
    QImage drawn{(m_size * scale).toSize(), QImage::Format_ARGB32_Premultiplied};
    drawn.fill(Qt::transparent);
    QPainter painter{&drawn};
    painter.setRenderHint(QPainter::Antialiasing);
    m_renderer.render(&painter, QRectF{QPointF{}, drawn.size()});
    return drawn;
}

void SvgModel::writePng(const QUrl &file, const QImage &image)
{
    const auto bytes{images::encode(image, "png")};
    if (!bytes) {
        emit exported(bytes.error());
        return;
    }
    kode::sdk::Files::write(file, *bytes, this, [this](std::expected<void, QString> written) {
        emit exported(written ? QString{} : written.error());
    });
}

void SvgModel::exportPng(const QUrl &file, qreal scale)
{
    const QImage drawn{image(scale)};
    if (drawn.isNull()) {
        emit exported(tr("There is nothing to export."));
        return;
    }
    writePng(file, drawn);
}

void SvgModel::exportSizes(const QUrl &file)
{
    QString base{file.toString()};
    if (base.endsWith(u".png"_s, Qt::CaseInsensitive)) {
        base.chop(4);
    }
    for (const qint32 scale : {1, 2, 3}) {
        const QImage drawn{image(scale)};
        if (drawn.isNull()) {
            emit exported(tr("There is nothing to export."));
            return;
        }
        writePng(QUrl{scale == 1 ? base + u".png"_s : u"%1@%2x.png"_s.arg(base).arg(scale)}, drawn);
    }
}

void SvgModel::exportIcns(const QUrl &file)
{
    if (!m_renderer.isValid() || m_size.isEmpty()) {
        emit exported(tr("There is nothing to export."));
        return;
    }
    // Square, the drawing fitted in it.
    QImage square{icnsSide, icnsSide, QImage::Format_ARGB32_Premultiplied};
    square.fill(Qt::transparent);
    {
        QPainter painter{&square};
        painter.setRenderHint(QPainter::Antialiasing);
        const QSizeF fitted{m_size.scaled(QSizeF{icnsSide, icnsSide}, Qt::KeepAspectRatio)};
        m_renderer.render(
            &painter,
            QRectF{QPointF{(icnsSide - fitted.width()) / 2, (icnsSide - fitted.height()) / 2}, fitted}
        );
    }
    const auto bytes{images::encode(square, "icns")};
    if (!bytes) {
        emit exported(bytes.error());
        return;
    }
    kode::sdk::Files::write(file, *bytes, this, [this](std::expected<void, QString> written) {
        emit exported(written ? QString{} : written.error());
    });
}

void SvgModel::copyAs(const QString &kind)
{
    auto data{std::make_unique<QMimeData>()};
    if (kind == u"png"_s) {
        const QImage drawn{image(copiedScale)};
        if (drawn.isNull()) {
            return;
        }
        data->setImageData(drawn);
    } else if (kind == u"svg"_s) {
        data->setData(u"image/svg+xml"_s, m_text.toUtf8());
        data->setText(m_text);
    } else if (kind == u"uri"_s) {
        data->setText(u"data:image/svg+xml;base64,"_s + QString::fromLatin1(m_text.toUtf8().toBase64()));
    } else {
        return;
    }
    QGuiApplication::clipboard()->setMimeData(data.release());
}

void SvgModel::makeMonochrome()
{
    QList<svg::TextEdit> edits;
    for (const QColor &color : svg::colors(m_text, m_source)) {
        edits.append(svg::replaceColor(m_text, m_source, color, u"currentColor"_s));
    }
    apply(edits);
}

void SvgModel::fitToContent()
{
    if (m_source.elements.isEmpty() || m_size.isEmpty()) {
        return;
    }
    QRectF content;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (element.selectable() && element.depth == 1 && !m_hidden.contains(index)) {
            const QRectF area{areaOf(index)};
            content = content.isNull() ? area : content.united(area);
        }
    }
    if (content.isEmpty()) {
        return;
    }
    const QRectF box{m_renderer.viewBoxF()};
    const QRectF units{inViewBox(content.topLeft()), inViewBox(content.bottomRight())};
    const svg::Element &root{m_source.elements.constFirst()};
    QList<svg::TextEdit> edits{svg::setAttribute(
        m_text,
        root,
        u"viewBox"_s,
        u"%1 %2 %3 %4"_s.arg(
            svg::number(units.x()),
            svg::number(units.y()),
            svg::number(units.width()),
            svg::number(units.height())
        )
    )};
    // The same pixels a unit.
    const qreal scale{m_size.width() / box.width()};
    if (root.attribute(u"width"_s) != nullptr) {
        edits.append(svg::setAttribute(m_text, root, u"width"_s, svg::number(units.width() * scale)));
    }
    if (root.attribute(u"height"_s) != nullptr) {
        edits.append(svg::setAttribute(m_text, root, u"height"_s, svg::number(units.height() * scale)));
    }
    apply(edits);
}

void SvgModel::setCanvas(qreal width, qreal height, const QString &viewBox)
{
    if (m_source.elements.isEmpty()) {
        return;
    }
    const svg::Element &root{m_source.elements.constFirst()};
    QList<svg::TextEdit> edits;
    edits.append(svg::setAttribute(m_text, root, u"width"_s, width > 0 ? svg::number(width) : QString{}));
    edits.append(svg::setAttribute(m_text, root, u"height"_s, height > 0 ? svg::number(height) : QString{}));
    if (!viewBox.trimmed().isEmpty()) {
        edits.append(svg::setAttribute(m_text, root, u"viewBox"_s, viewBox.simplified()));
    }
    apply(edits);
}

void SvgModel::centerContent()
{
    QList<qint32> top;
    QRectF content;
    for (qint32 index{0}; index < m_source.elements.size(); ++index) {
        const svg::Element &element{m_source.elements.at(index)};
        if (element.selectable() && element.depth == 1) {
            top.emplace_back(index);
            const QRectF area{areaOf(index)};
            content = content.isNull() ? area : content.united(area);
        }
    }
    if (content.isEmpty()) {
        return;
    }
    const QPointF by{QRectF{QPointF{}, m_size}.center() - content.center()};
    QList<svg::TextEdit> edits;
    for (const qint32 index : top) {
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

qint64 SvgModel::optimizedSize(qint32 decimals) const
{
    return svg::optimized(m_text, {.decimals = decimals}).toUtf8().size();
}

void SvgModel::optimize(qint32 decimals)
{
    applyText(svg::optimized(m_text, {.decimals = decimals}));
}
