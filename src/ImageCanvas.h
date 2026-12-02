#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include "ImageEditor.h"

// An editor's image as a texture, at its own size in pixels (scaled by its
// parent, `zoom`): shrunk, the texture is a smaller copy (halved until the
// screen's pixels need no more), never mipmapped; its pixels sharp when
// `pixelated`. As an Item, it is what QtQuick.Effects work on.
class ImageCanvas : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ImageEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(bool pixelated READ pixelated WRITE setPixelated NOTIFY pixelatedChanged)
    // How large it shows: its parent's scale.
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
public:
    explicit ImageCanvas(QQuickItem *parent = nullptr);

    [[nodiscard]] ImageEditor *editor() const { return m_editor.data(); }
    void setEditor(ImageEditor *editor);
    [[nodiscard]] bool pixelated() const noexcept { return (m_flags & Pixelated) != 0U; }
    void setPixelated(bool pixelated);
    [[nodiscard]] qreal zoom() const noexcept { return m_zoom; }
    void setZoom(qreal zoom);

signals:
    void editorChanged();
    void pixelatedChanged();
    void zoomChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;

private:
    static constexpr quint64 Pixelated{1U};
    static constexpr quint64 ImageChanged{2U};

    void imageChanged();
    // The texture's size as a part of the image's: 1, 1/2, 1/4…
    [[nodiscard]] qreal level() const;

    QPointer<ImageEditor> m_editor;
    QMetaObject::Connection m_changed;
    quint64 m_flags{ImageChanged};
    qreal m_zoom{1};
    // The texture's level; 0: none yet.
    qreal m_level{0};
};
