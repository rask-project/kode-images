#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include "ImageEditor.h"

// An editor's image as a texture, at its own size in pixels (scaled by its
// parent): mipmapped when shrunk, its pixels sharp when `pixelated`. As an
// Item, it is what QtQuick.Effects work on.
class ImageCanvas : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ImageEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(bool pixelated READ pixelated WRITE setPixelated NOTIFY pixelatedChanged)
public:
    explicit ImageCanvas(QQuickItem *parent = nullptr);

    [[nodiscard]] ImageEditor *editor() const { return m_editor.data(); }
    void setEditor(ImageEditor *editor);
    [[nodiscard]] bool pixelated() const noexcept { return (m_flags & Pixelated) != 0U; }
    void setPixelated(bool pixelated);

signals:
    void editorChanged();
    void pixelatedChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;

private:
    static constexpr quint64 Pixelated{1U};
    static constexpr quint64 ImageChanged{2U};

    void imageChanged();

    QPointer<ImageEditor> m_editor;
    QMetaObject::Connection m_changed;
    quint64 m_flags{ImageChanged};
};
