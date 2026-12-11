#pragma once

#include "SvgPath.h"
#include "SvgSource.h"

#include <Kode/Sdk/DocumentRef.h>
#include <Kode/Sdk/ViewRef.h>

#include <QObject>
#include <QPointer>
#include <QSvgRenderer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

class QPainter;

// A document's SVG as the editor sees it: its elements read from the text,
// drawn by a renderer (each element named, those hidden while looking
// hidden, a drag's change shown), the elements chosen and every edit, each
// one edit of the text (one undo step of Kode's). The element chosen is the
// source's selection (`view`). Coordinates "in the image" are its pixels at
// 1:1 (`imageSize`); "units" are the view box's.
class SvgModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kode::sdk::DocumentRef *document READ document WRITE setDocument NOTIFY documentChanged)
    // The split's editor (Workspace.activeView): the source's selection follows the element chosen.
    Q_PROPERTY(kode::sdk::ViewRef *view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY sourceChanged)
    // Why it cannot be drawn (not well-formed); empty: it can.
    Q_PROPERTY(QString error READ error NOTIFY sourceChanged)
    Q_PROPERTY(QSizeF imageSize READ imageSize NOTIFY sourceChanged)
    Q_PROPERTY(QRectF viewBox READ viewBox NOTIFY sourceChanged)
    // The groups and drawn elements, in order: {index, label, name, depth, hidden}.
    Q_PROPERTY(QVariantList layers READ layers NOTIFY sourceChanged)
    Q_PROPERTY(QVariantList colors READ colors NOTIFY sourceChanged)
    // What Qt's renderer said it does not draw, each once.
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY sourceChanged)
    Q_PROPERTY(QString title READ title NOTIFY sourceChanged)
    Q_PROPERTY(QString description READ description NOTIFY sourceChanged)

    // The elements chosen (indices), the primary one last; its area and the bounds of all, in the image.
    Q_PROPERTY(QVariantList selection READ selection WRITE setSelection NOTIFY selectionChanged)
    Q_PROPERTY(qint32 selected READ selected WRITE setSelected NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList selectionAreas READ selectionAreas NOTIFY areasChanged)
    Q_PROPERTY(QRectF selectionBounds READ selectionBounds NOTIFY areasChanged)
    Q_PROPERTY(QRectF selectedArea READ selectedArea NOTIFY areasChanged)
    // The primary element: what the inspector shows.
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedTag READ selectedTag NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedLabel READ selectedLabel NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedClasses READ selectedClasses NOTIFY selectionChanged)
    // Its geometry's attributes: {name, value}.
    Q_PROPERTY(QVariantList selectedAttributes READ selectedAttributes NOTIFY selectionChanged)
    // A <text>'s content; hasContent false when it holds elements (or is not text).
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedContent READ selectedContent NOTIFY selectionChanged)
    Q_PROPERTY(QString fill READ fill NOTIFY selectionChanged)
    Q_PROPERTY(QString stroke READ stroke NOTIFY selectionChanged)
    // The gradient its fill (else its stroke) refers to: its stops {index, offset, color, opacity}.
    Q_PROPERTY(QVariantList gradientStops READ gradientStops NOTIFY selectionChanged)
    Q_PROPERTY(bool canGroup READ canGroup NOTIFY selectionChanged)
    Q_PROPERTY(bool canUngroup READ canUngroup NOTIFY selectionChanged)
    Q_PROPERTY(bool canCombine READ canCombine NOTIFY selectionChanged)
    Q_PROPERTY(bool isPath READ isPath NOTIFY selectionChanged)

    // The element under the pointer and its area.
    Q_PROPERTY(qint32 hovered READ hovered WRITE setHovered NOTIFY hoveredChanged)
    Q_PROPERTY(QRectF hoveredArea READ hoveredArea NOTIFY hoveredChanged)

    // The primary path's points while editing them: {x, y, anchor, command, index} in the image.
    Q_PROPERTY(bool editingPath READ editingPath WRITE setEditingPath NOTIFY pathChanged)
    Q_PROPERTY(QVariantList pathNodes READ pathNodes NOTIFY pathChanged)
    Q_PROPERTY(qint32 pathNode READ pathNode WRITE setPathNode NOTIFY pathChanged)
    // A drag being shown, not written yet.
    Q_PROPERTY(bool live READ live NOTIFY drawingChanged)

public:
    explicit SvgModel(QObject *parent = nullptr);
    ~SvgModel() override;
    Q_DISABLE_COPY_MOVE(SvgModel)

    [[nodiscard]] kode::sdk::DocumentRef *document() const { return m_document.data(); }
    void setDocument(kode::sdk::DocumentRef *document);
    [[nodiscard]] kode::sdk::ViewRef *view() const { return m_view.data(); }
    void setView(kode::sdk::ViewRef *view);
    [[nodiscard]] bool ready() const { return m_renderer.isValid(); }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QSizeF imageSize() const { return m_size; }
    [[nodiscard]] QRectF viewBox() const { return m_renderer.viewBoxF(); }
    [[nodiscard]] QVariantList layers() const;
    [[nodiscard]] QVariantList colors() const;
    [[nodiscard]] QStringList warnings() const { return m_warnings; }
    [[nodiscard]] QString title() const;
    [[nodiscard]] QString description() const;

    [[nodiscard]] QVariantList selection() const;
    void setSelection(const QVariantList &selection);
    [[nodiscard]] qint32 selected() const noexcept { return m_selection.isEmpty() ? -1 : m_selection.constLast(); }
    void setSelected(qint32 selected);
    [[nodiscard]] QVariantList selectionAreas() const;
    [[nodiscard]] QRectF selectionBounds() const;
    [[nodiscard]] QRectF selectedArea() const { return areaOf(selected()); }
    [[nodiscard]] QString selectedName() const;
    [[nodiscard]] QString selectedTag() const;
    [[nodiscard]] QString selectedId() const;
    [[nodiscard]] QString selectedLabel() const;
    [[nodiscard]] QString selectedClasses() const { return attribute(QStringLiteral("class")); }
    [[nodiscard]] QVariantList selectedAttributes() const;
    [[nodiscard]] bool hasContent() const;
    [[nodiscard]] QString selectedContent() const;
    [[nodiscard]] QString fill() const { return value(QStringLiteral("fill")); }
    [[nodiscard]] QString stroke() const { return value(QStringLiteral("stroke")); }
    [[nodiscard]] QVariantList gradientStops() const;
    [[nodiscard]] bool canGroup() const;
    [[nodiscard]] bool canUngroup() const;
    [[nodiscard]] bool canCombine() const;
    [[nodiscard]] bool isPath() const;

    [[nodiscard]] qint32 hovered() const noexcept { return m_hovered; }
    void setHovered(qint32 hovered);
    [[nodiscard]] QRectF hoveredArea() const { return areaOf(m_hovered); }

    [[nodiscard]] bool editingPath() const noexcept { return m_editingPath; }
    void setEditingPath(bool editing);
    [[nodiscard]] QVariantList pathNodes() const;
    [[nodiscard]] qint32 pathNode() const noexcept { return m_pathNode; }
    void setPathNode(qint32 node);
    [[nodiscard]] bool live() const { return !m_live.isEmpty(); }

    // Drawn at `target` (the image's whole area there).
    void render(QPainter &painter, const QRectF &target);
    // The text drawn (ids given, hidden ones hidden, a drag shown), for another renderer.
    [[nodiscard]] QByteArray drawnText() const { return m_drawn; }

    // Choosing.
    Q_INVOKABLE [[nodiscard]] qint32 elementAt(QPointF point);
    // The shape under `point` below the one chosen there (round to the top).
    Q_INVOKABLE [[nodiscard]] qint32 elementBelow(QPointF point);
    // `index` chosen alone, or added (taken away when already chosen).
    Q_INVOKABLE void choose(qint32 index, bool toggle);
    // What `area` (in the image) touches, added or alone.
    Q_INVOKABLE void chooseIn(QRectF area, bool add);
    Q_INVOKABLE void chooseNext(qint32 step);
    Q_INVOKABLE void chooseAll();
    Q_INVOKABLE void selectParent();
    // Every shape whose `property` (fill, stroke) is the primary one's.
    Q_INVOKABLE void chooseSame(const QString &property);
    // The element at the source's caret chosen.
    Q_INVOKABLE void followSource();

    // The primary element's own value of `property` (empty: inherited), and where an inherited one comes from:
    // {index (-1 none, -2 a style sheet), label}.
    Q_INVOKABLE [[nodiscard]] QString value(const QString &property) const;
    Q_INVOKABLE [[nodiscard]] QVariantMap origin(const QString &property) const;
    Q_INVOKABLE [[nodiscard]] QColor colorOf(const QString &value) const { return QColor::fromString(value); }

    // Values (each chosen element's).
    Q_INVOKABLE void setColor(const QString &property, const QColor &color);
    Q_INVOKABLE void setValue(const QString &property, const QString &value);
    Q_INVOKABLE void replaceColor(const QColor &from, const QColor &to);
    // The primary element's.
    Q_INVOKABLE void setAttributeValue(const QString &name, const QString &value);
    Q_INVOKABLE void renameId(const QString &id);
    Q_INVOKABLE void setLabel(const QString &label);
    Q_INVOKABLE void setContent(const QString &content);
    Q_INVOKABLE void setStop(qint32 stop, const QString &offset, const QColor &color, const QString &opacity);
    Q_INVOKABLE void addStop();
    Q_INVOKABLE void removeStop(qint32 stop);
    Q_INVOKABLE void setTitle(const QString &title);
    Q_INVOKABLE void setDescription(const QString &description);
    Q_INVOKABLE void toggleHidden(qint32 index);
    // A group's elements left out of the layers, or listed again.
    Q_INVOKABLE void toggleCollapsed(qint32 index);

    // Structure.
    Q_INVOKABLE void moveSelected(QPointF by);
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void duplicate();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void reorder(qint32 step);
    Q_INVOKABLE void moveLayer(qint32 index, qint32 target, bool after);
    Q_INVOKABLE void group();
    Q_INVOKABLE void ungroup();

    // Geometry, in the image unless said.
    Q_INVOKABLE void flip(bool horizontally);
    // "left", "center", "right", "top", "middle", "bottom".
    Q_INVOKABLE void align(const QString &edge);
    Q_INVOKABLE void distribute(bool horizontally);
    // The selection's bounds in units, and set to `bounds` (moved and scaled).
    Q_INVOKABLE [[nodiscard]] QRectF boundsInUnits() const;
    Q_INVOKABLE void setBoundsInUnits(QRectF bounds);
    Q_INVOKABLE void applyTransform();
    // A change shown while dragging: moved by `move`, scaled by `scale` about `anchor`, turned by `angle` degrees
    // about `anchor`.
    Q_INVOKABLE void setLive(QPointF move, QPointF scale, QPointF anchor, qreal angle);
    Q_INVOKABLE void commitLive();
    Q_INVOKABLE void clearLive();

    // Snapping a moving area (in the image) to the other shapes and the canvas: {dx, dy, xs, ys}.
    Q_INVOKABLE void beginSnapping();
    Q_INVOKABLE [[nodiscard]] QVariantMap snap(QRectF area, qreal reach) const;
    // The gaps between the selection and `index`: each {x1, y1, x2, y2, length} in the image, length in units.
    Q_INVOKABLE [[nodiscard]] QVariantList distances(qint32 index) const;
    Q_INVOKABLE [[nodiscard]] QPointF toUnits(QPointF point) const;

    // Drawing and paths.
    // "rect", "ellipse", "line": over `area` (a line from its top left to its bottom right).
    Q_INVOKABLE void addShape(const QString &kind, QPointF from, QPointF to);
    Q_INVOKABLE void addText(QPointF at);
    Q_INVOKABLE void movePathNode(qint32 node, QPointF to, bool finished);
    Q_INVOKABLE void removePathNode();
    Q_INVOKABLE void insertPathNode(QPointF at);
    // "union", "subtract", "intersect", "exclude".
    Q_INVOKABLE void combine(const QString &how);
    Q_INVOKABLE void strokeToPath();
    Q_INVOKABLE void convertToPath();

    // Icons.
    Q_INVOKABLE void makeMonochrome();
    Q_INVOKABLE void fitToContent();
    Q_INVOKABLE void setCanvas(qreal width, qreal height, const QString &viewBox);
    Q_INVOKABLE void centerContent();
    Q_INVOKABLE void exportPng(const QUrl &file, qreal scale);
    // name.png, name@2x.png, name@3x.png beside `file` (name.png).
    Q_INVOKABLE void exportSizes(const QUrl &file);
    Q_INVOKABLE void exportIcns(const QUrl &file);
    // "png", "svg", "uri".
    Q_INVOKABLE void copyAs(const QString &kind);

    // Clean-up: the size after, and made.
    Q_INVOKABLE [[nodiscard]] qint64 optimizedSize(qint32 decimals) const;
    Q_INVOKABLE [[nodiscard]] qint64 size() const { return m_text.toUtf8().size(); }
    Q_INVOKABLE void optimize(qint32 decimals);

signals:
    void documentChanged();
    void viewChanged();
    void sourceChanged();
    void selectionChanged();
    void areasChanged();
    void hoveredChanged();
    void pathChanged();
    // What is drawn changed: draw again.
    void drawingChanged();
    void exported(const QString &error);
    // Something it could not do, said.
    void failed(const QString &message);

private:
    void read();
    // The renderer on the text as shown.
    void load();
    void showSelection();
    [[nodiscard]] const svg::Element *element(qint32 index) const;
    [[nodiscard]] QString attribute(const QString &name) const;
    [[nodiscard]] QRectF areaOf(qint32 index) const;
    [[nodiscard]] QPointF inViewBox(QPointF point) const;
    // The image from `index`'s parent's units, and from its own (its transform too).
    [[nodiscard]] QTransform parentToImage(qint32 index) const;
    [[nodiscard]] QTransform ownToImage(qint32 index) const;
    // The chosen elements, none inside another.
    [[nodiscard]] QList<qint32> chosen() const;
    // `matrix` in the image made for each chosen element.
    [[nodiscard]] QList<svg::TextEdit> transformEdits(const QTransform &matrix) const;
    // `edits` of the text read made, as one edit; the elements at `chosen` (positions after it) then chosen.
    bool apply(const QList<svg::TextEdit> &edits, const QList<qint64> &chosen = {}, bool keepSelection = true);
    bool applyText(const QString &text, const QList<qint64> &chosen = {}, bool keepSelection = true);
    bool applyChange(const svg::Change &change) { return apply(change.edits, change.chosen, false); }
    // The primary element's outline in the image (its own transform and parents' too).
    [[nodiscard]] std::optional<QPainterPath> outlineInImage(qint32 index) const;
    // `path` (in the image) as a <path> in place of `index` (`look` its attributes), the rest of `removed` gone.
    void replaceWithPath(qint32 index, const QPainterPath &path, const QString &look, const QList<qint32> &removed);
    [[nodiscard]] QImage image(qreal scale);
    void writePng(const QUrl &file, const QImage &image);
    [[nodiscard]] svg::Path editedPath() const;

    svg::Source m_source;
    QSvgRenderer m_renderer;
    QTimer m_reading;
    QPointer<kode::sdk::DocumentRef> m_document;
    QPointer<kode::sdk::ViewRef> m_view;
    QMetaObject::Connection m_changed;
    QString m_text;
    QString m_error;
    QByteArray m_drawn;
    QStringList m_warnings;
    QList<qint32> m_selection;
    QList<qint32> m_hidden;
    QList<qint32> m_collapsed;
    // A drag's change, drawn and not written.
    QList<svg::TextEdit> m_live;
    // Where snapping may go: x and y lines in the image.
    QList<qreal> m_snapX;
    QList<qreal> m_snapY;
    QSizeF m_size;
    QString m_lastFill;
    qint64 m_version{-1};
    qint32 m_hovered{-1};
    qint32 m_pathNode{-1};
    bool m_editingPath{false};
    // The selection's change came from the source: not sent back to it.
    bool m_following{false};
};
