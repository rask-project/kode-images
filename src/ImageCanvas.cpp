#include "ImageCanvas.h"

#include <QQuickWindow>
#include <QSGImageNode>

#include <memory>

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
        node->setTexture(window()->createTextureFromImage(image, QQuickWindow::TextureHasMipmaps));
        // Mipmaps serve only when shrunk; pixelated is only when enlarged, so this never changes.
        node->setMipmapFiltering(QSGTexture::Linear);
        m_flags &= ~ImageChanged;
    }
    node->setFiltering(pixelated() ? QSGTexture::Nearest : QSGTexture::Linear);
    node->setRect(boundingRect());
    return node.release();
}
