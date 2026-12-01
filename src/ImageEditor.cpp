#include "ImageEditor.h"

#include <Kode/Sdk/Files.h>

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>

#include <utility>

namespace
{

// Bytes of undo kept (whole images): the oldest steps go first.
constexpr qint64 historyBudget{512LL * 1024 * 1024};

// Runs `work` on a worker, then `done` with its result on the GUI thread unless `editor` went.
template <typename Work, typename Done> void onWorker(ImageEditor *editor, Work work, Done done)
{
    QThreadPool::globalInstance()->start(
        [guard = QPointer<ImageEditor>{editor}, work = std::move(work), done = std::move(done)]() mutable {
            auto result{work()};
            QMetaObject::invokeMethod(
                QCoreApplication::instance(),
                [guard, done = std::move(done), result = std::move(result)]() mutable {
                    if (!guard.isNull()) {
                        done(*guard, std::move(result));
                    }
                },
                Qt::QueuedConnection
            );
        }
    );
}

} // namespace

ImageEditor::ImageEditor(QObject *parent) : QObject{parent}, m_history{historyBudget} {}

void ImageEditor::setUrl(const QUrl &url)
{
    if (m_url == url) {
        return;
    }
    m_url = url;
    emit urlChanged();
    read();
}

void ImageEditor::reload()
{
    read();
}

void ImageEditor::read()
{
    const quint64 generation{++m_generation};
    if (m_url.isEmpty()) {
        m_status = Status::Empty;
        m_history.reset({});
        emit statusChanged();
        emit imageChanged();
        return;
    }
    m_status = Status::Loading;
    emit statusChanged();
    kode::sdk::Files::read(m_url, this, [this, generation](std::expected<QByteArray, QString> bytes) {
        if (generation != m_generation) {
            return;
        }
        if (!bytes) {
            fail(bytes.error());
            return;
        }
        m_fileSize = bytes->size();
        onWorker(
            this,
            [bytes = std::move(*bytes)] { return images::decode(bytes); },
            [generation](ImageEditor &editor, std::expected<images::Decoded, QString> result) {
                editor.decoded(generation, result);
            }
        );
    });
}

void ImageEditor::decoded(quint64 generation, const std::expected<images::Decoded, QString> &result)
{
    if (generation != m_generation) {
        return;
    }
    if (!result) {
        fail(result.error());
        return;
    }
    m_format = result->format.isEmpty() ? images::formatFor(m_url.fileName()) : result->format;
    m_frames = result->frames;
    m_error.clear();
    m_history.reset(result->image);
    m_status = Status::Ready;
    emit statusChanged();
    emit imageChanged();
}

void ImageEditor::fail(const QString &error)
{
    m_error = error;
    m_status = Status::Failed;
    emit statusChanged();
}

void ImageEditor::edit(QImage image)
{
    if (m_status != Status::Ready || image.isNull()) {
        return;
    }
    m_history.push(std::move(image));
    emit imageChanged();
}

void ImageEditor::rotate(qint32 quarterTurns)
{
    edit(images::rotated(image(), quarterTurns));
}

void ImageEditor::flip(bool horizontally)
{
    edit(images::flipped(image(), horizontally));
}

void ImageEditor::crop(const QRect &area)
{
    if (area.intersected(image().rect()) != image().rect()) {
        edit(images::cropped(image(), area));
    }
}

void ImageEditor::resize(const QSize &size)
{
    if (!size.isEmpty() && size != image().size()) {
        edit(images::resized(image(), size));
    }
}

void ImageEditor::replace(const QVariant &image)
{
    QImage made{image.value<QImage>()};
    if (made.size() == this->image().size()) {
        edit(std::move(made).convertToFormat(
            this->image().hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32
        ));
    }
}

void ImageEditor::undo()
{
    m_history.undo();
    emit imageChanged();
}

void ImageEditor::redo()
{
    m_history.redo();
    emit imageChanged();
}

void ImageEditor::revert()
{
    m_history.revert();
    emit imageChanged();
}

void ImageEditor::save()
{
    if (!writable()) {
        emit saved(tr("Kode cannot write %1 files: export the image instead.").arg(format()));
        return;
    }
    write(m_url, m_format, &ImageEditor::saved);
}

void ImageEditor::exportTo(const QUrl &file)
{
    const QByteArray format{images::formatFor(file.fileName())};
    if (!images::canWrite(format)) {
        emit exported(tr("Kode cannot write .%1 files.").arg(QString::fromLatin1(format)));
        return;
    }
    write(file, format, &ImageEditor::exported);
}

void ImageEditor::write(const QUrl &file, const QByteArray &format, void (ImageEditor::*done)(const QString &))
{
    ++m_saving;
    emit savingChanged();
    const bool own{file == m_url};
    onWorker(
        this,
        [image = image(), format] { return images::encode(image, format); },
        [file, own, done, state = image()](ImageEditor &editor, std::expected<QByteArray, QString> bytes) {
            const auto finish{[&editor, own, done, state](const QString &error) {
                --editor.m_saving;
                emit editor.savingChanged();
                // Saved what is still shown: no longer modified.
                if (error.isEmpty() && own && editor.image().constBits() == state.constBits()) {
                    editor.m_history.markSaved();
                    emit editor.imageChanged();
                }
                emit(editor.*done)(error);
            }};
            if (!bytes) {
                finish(bytes.error());
                return;
            }
            const qint64 size{bytes->size()};
            kode::sdk::Files::write(
                file,
                *bytes,
                &editor,
                [&editor, own, size, finish](std::expected<void, QString> written) {
                    if (written && own) {
                        editor.m_fileSize = size;
                        emit editor.statusChanged();
                    }
                    finish(written ? QString{} : written.error());
                }
            );
        }
    );
}
