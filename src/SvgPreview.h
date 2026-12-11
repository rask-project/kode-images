#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

class SvgModel;

// A model's SVG drawn at any zoom (the part in view: `origin` is where the
// image's corner is in the item): drawn once into a texture a little larger
// than the view, which scrolling moves and zooming stretches until it
// settles. Drawn by Qt's renderer, or by the system's (`system`: CSS and
// filters Qt does not draw).
class SvgPreview : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SvgModel *model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(QPointF origin READ origin WRITE setOrigin NOTIFY originChanged)
    Q_PROPERTY(bool system READ system WRITE setSystem NOTIFY systemChanged)
public:
    explicit SvgPreview(QQuickItem *parent = nullptr);

    [[nodiscard]] SvgModel *model() const { return m_model.data(); }
    void setModel(SvgModel *model);
    [[nodiscard]] qreal zoom() const noexcept { return m_zoom; }
    void setZoom(qreal zoom);
    [[nodiscard]] QPointF origin() const noexcept { return m_origin; }
    void setOrigin(QPointF origin);
    [[nodiscard]] bool system() const noexcept { return m_system; }
    void setSystem(bool system);

signals:
    void modelChanged();
    void zoomChanged();
    void originChanged();
    void systemChanged();

protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    static constexpr quint32 TileChanged{1U};
    // What is drawn is out of date (the text, an animation).
    static constexpr quint32 Stale{2U};

    void redraw();

    QTimer m_settling;
    // Drawn, until it becomes the texture; and where, in the zoomed image's coordinates, at which zoom (0: none).
    QImage m_tile;
    QRectF m_tileRect;
    QPointer<SvgModel> m_model;
    QMetaObject::Connection m_drawing;
    QPointF m_origin;
    qreal m_zoom{1};
    qreal m_tileZoom{0};
    quint32 m_flags{0};
    bool m_system{false};
};

// A model's SVG at the item's size (kept in proportion), as an icon shows at small sizes.
class SvgThumbnail : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SvgModel *model READ model WRITE setModel NOTIFY modelChanged)
public:
    explicit SvgThumbnail(QQuickItem *parent = nullptr);

    [[nodiscard]] SvgModel *model() const { return m_model.data(); }
    void setModel(SvgModel *model);
    void paint(QPainter *painter) override;

signals:
    void modelChanged();

private:
    QPointer<SvgModel> m_model;
    QMetaObject::Connection m_drawing;
};
