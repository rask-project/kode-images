#include "ImageCanvas.h"

#include "ImageOps.h"

#include <QQuickWindow>
#include <QSGImageNode>

#include <cmath>
#include <memory>

namespace
{

// The smallest texture: a 64th of the image.
constexpr qreal smallestLevel{1.0 / 64};

} // namespace

ImageCanvas::ImageCanvas(QQuickItem *parent) : QQuickItem{parent}
{
    setFlag(ItemHasContents);
}

void ImageCanvas::setEditor(ImageEditor *editor)
{
    if (m_editor == editor) {
        return;
    }
    disconnect(m_changed);
    m_editor = editor;
    if (editor != nullptr) {
        m_changed = connect(editor, &ImageEditor::shownChanged, this, &ImageCanvas::imageChanged);
    }
    emit editorChanged();
    imageChanged();
}

void ImageCanvas::setPixelated(bool pixelated)
{
    if (this->pixelated() == pixelated) {
        return;
    }
    m_flags = pixelated ? (m_flags | Pixelated) : (m_flags & ~Pixelated);
    emit pixelatedChanged();
    update();
}

void ImageCanvas::setZoom(qreal zoom)
{
    if (qFuzzyCompare(m_zoom, zoom)) {
        return;
    }
    m_zoom = zoom;
    emit zoomChanged();
    if (!qFuzzyCompare(level(), m_level)) {
        m_flags |= ImageChanged;
        update();
    }
}

qreal ImageCanvas::level() const
{
    const qreal ratio{window() != nullptr ? window()->effectiveDevicePixelRatio() : 1};
    const qreal shown{m_zoom * ratio};
    if (pixelated() || shown >= 1 || shown <= 0) {
        return 1;
    }
    // At most twice the screen's pixels: smooth enough without mipmaps.
    return std::max(smallestLevel, std::exp2(std::ceil(std::log2(shown))));
}

void ImageCanvas::imageChanged()
{
    m_flags |= ImageChanged;
    const QSize size{m_editor.isNull() ? QSize{} : m_editor->size()};
    setImplicitSize(size.width(), size.height());
    update();
}

QSGNode *ImageCanvas::updatePaintNode(QSGNode *old, UpdatePaintNodeData * /*data*/)
{
    const QImage none;
    const QImage &image{m_editor.isNull() ? none : m_editor->shown()};
    if (image.isNull() || width() <= 0 || height() <= 0) {
        // The old node goes with its texture.
        const std::unique_ptr<QSGNode> gone{old};
        return nullptr;
    }
    std::unique_ptr<QSGImageNode> node{static_cast<QSGImageNode *>(old)};
    if (node == nullptr) {
        node.reset(window()->createImageNode());
        node->setOwnsTexture(true);
        m_flags |= ImageChanged;
    }
    if ((m_flags & ImageChanged) != 0U) {
        m_level = level();
        node->setTexture(window()->createTextureFromImage(images::reduced(image, qRound(1 / m_level))));
        m_flags &= ~ImageChanged;
    }
    node->setFiltering(pixelated() ? QSGTexture::Nearest : QSGTexture::Linear);
    node->setRect(boundingRect());
    return node.release();
}
