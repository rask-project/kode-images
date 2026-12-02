#pragma once

#include "SvgSource.h"

#include <Kode/Sdk/DocumentRef.h>

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QSvgRenderer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// A document's SVG drawn at any zoom (the part in view: `origin` is where
// the image's corner is in the item), as it is edited: drawn once into a
// texture a little larger than the view, which scrolling moves and zooming
// stretches until it settles; an element chosen by
// a click, its colors changed in the text (one undo step each, Kode's).
// Coordinates "in the image" are its pixels at 1:1 (`imageSize`).
class SvgPreview : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kode::sdk::DocumentRef *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(QPointF origin READ origin WRITE setOrigin NOTIFY originChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY sourceChanged)
    // Why it cannot be drawn (not well-formed); empty: it can.
    Q_PROPERTY(QString error READ error NOTIFY sourceChanged)
    Q_PROPERTY(QSizeF imageSize READ imageSize NOTIFY sourceChanged)
    // The groups and drawn elements, in order: {index, label, name, depth, hidden}.
    Q_PROPERTY(QVariantList layers READ layers NOTIFY sourceChanged)
    // The colors the text uses, by first use.
    Q_PROPERTY(QVariantList colors READ colors NOTIFY sourceChanged)
    // The element chosen (-1: none), its area in the image, name, and what it declares.
    Q_PROPERTY(qint32 selected READ selected WRITE setSelected NOTIFY selectionChanged)
    Q_PROPERTY(QRectF selectedArea READ selectedArea NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectionChanged)
    Q_PROPERTY(QString fill READ fill NOTIFY selectionChanged)
    Q_PROPERTY(QString stroke READ stroke NOTIFY selectionChanged)
public:
    explicit SvgPreview(QQuickItem *parent = nullptr);

    [[nodiscard]] kode::sdk::DocumentRef *document() const { return m_document.data(); }
    void setDocument(kode::sdk::DocumentRef *document);
    [[nodiscard]] qreal zoom() const noexcept { return m_zoom; }
    void setZoom(qreal zoom);
    [[nodiscard]] QPointF origin() const noexcept { return m_origin; }
    void setOrigin(QPointF origin);
    [[nodiscard]] bool ready() const { return m_renderer.isValid(); }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QSizeF imageSize() const { return m_size; }
    [[nodiscard]] QVariantList layers() const;
    [[nodiscard]] QVariantList colors() const;
    [[nodiscard]] qint32 selected() const noexcept { return m_selected; }
    void setSelected(qint32 selected);
    [[nodiscard]] QRectF selectedArea() const;
    [[nodiscard]] QString selectedName() const;
    [[nodiscard]] QString fill() const { return declared(QStringLiteral("fill")); }
    [[nodiscard]] QString stroke() const { return declared(QStringLiteral("stroke")); }

    // The drawn element at `point` in the image, the topmost; -1: none.
    Q_INVOKABLE [[nodiscard]] qint32 elementAt(QPointF point);
    // The group around the element chosen.
    Q_INVOKABLE void selectParent();
    // The chosen element's `property` (fill, stroke) as `color`.
    Q_INVOKABLE void setColor(const QString &property, const QColor &color);
    // Every use of `from` in the text as `to`.
    Q_INVOKABLE void replaceColor(const QColor &from, const QColor &to);
    // A declared value as a color: invalid for none, url(#…), currentColor, inherited.
    Q_INVOKABLE [[nodiscard]] QColor colorOf(const QString &value) const { return QColor::fromString(value); }
    // Shown or not here, the text left as it is.
    Q_INVOKABLE void toggleHidden(qint32 index);
    // Drawn at `scale` times its size into a PNG at `file`: exported(error).
    Q_INVOKABLE void exportPng(const QUrl &file, qreal scale);

signals:
    void documentChanged();
    void zoomChanged();
    void originChanged();
    void sourceChanged();
    void selectionChanged();
    void exported(const QString &error);

protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    static constexpr quint32 TileChanged{1U};
    // What is drawn is out of date (the text, an animation).
    static constexpr quint32 Stale{2U};

    void read();
    void draw();
    // What is drawn is out of date: drawn again.
    void redraw();
    [[nodiscard]] QString declared(const QString &property) const;
    [[nodiscard]] QRectF areaOf(qint32 index) const;
    [[nodiscard]] QPointF inViewBox(QPointF point) const;
    void apply(QList<svg::TextEdit> edits);

    svg::Source m_source;
    QSvgRenderer m_renderer;
    QTimer m_reading;
    // A zoom drawn again once it stops changing.
    QTimer m_settling;
    // Drawn, until it becomes the texture; and where, in the zoomed image's coordinates, at which zoom (0: none).
    QImage m_tile;
    QRectF m_tileRect;
    QPointer<kode::sdk::DocumentRef> m_document;
    QMetaObject::Connection m_changed;
    // The text read, and its version: edits are made against it.
    QString m_text;
    QString m_error;
    QList<qint32> m_hidden;
    QSizeF m_size;
    QPointF m_origin;
    qint64 m_version{-1};
    qreal m_zoom{1};
    qreal m_tileZoom{0};
    qint32 m_selected{-1};
    quint32 m_flags{0};
};
