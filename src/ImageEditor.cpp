#include "ImageEditor.h"

#include <Kode/Sdk/Files.h>

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>
#include <QThreadPool>

#include <cmath>
#include <utility>

namespace
{

// Bytes of undo kept (whole images): the oldest steps go first, one always kept.
constexpr qint64 historyBudget{128LL * 1024 * 1024};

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

ImageEditor::ImageEditor(QObject *parent) : QObject{parent}, m_history{historyBudget}
{
    connect(this, &ImageEditor::imageChanged, this, &ImageEditor::shownChanged);
}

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
            [bytes = *bytes] { return images::decode(bytes); },
            [generation, bytes = std::move(*bytes)](ImageEditor &editor, std::expected<images::Decoded, QString> result) {
                editor.decoded(generation, result, bytes);
            }
        );
    });
}

void ImageEditor::decoded(quint64 generation, const std::expected<images::Decoded, QString> &result, QByteArray bytes)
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
    m_metadata = result->metadata;
    m_error.clear();
    m_history.reset(result->image);
    m_status = Status::Ready;
    animate(m_frames > 1 ? std::move(bytes) : QByteArray{});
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

void ImageEditor::animate(QByteArray bytes)
{
    m_animation.reset();
    m_animationBuffer.reset();
    m_frame = {};
    m_animationBytes = std::move(bytes);
    if (m_animationBytes.isEmpty()) {
        return;
    }
    m_animationBuffer = std::make_unique<QBuffer>(&m_animationBytes);
    m_animationBuffer->open(QIODevice::ReadOnly);
    m_animation = std::make_unique<QMovie>(m_animationBuffer.get());
    connect(m_animation.get(), &QMovie::frameChanged, this, [this] {
        m_frame = m_animation->currentImage();
        emit shownChanged();
    });
    if (m_playing) {
        m_animation->start();
    }
}

void ImageEditor::setPlaying(bool playing)
{
    if (m_playing == playing) {
        return;
    }
    m_playing = playing;
    emit playingChanged();
    if (m_animation != nullptr) {
        m_animation->setPaused(!playing);
        if (playing && m_animation->state() == QMovie::NotRunning) {
            m_animation->start();
        }
    }
}

void ImageEditor::setComparing(bool comparing)
{
    if (m_comparing == comparing) {
        return;
    }
    m_comparing = comparing;
    emit shownChanged();
}

const QImage &ImageEditor::shown() const
{
    if (m_comparing && m_history.saved() != nullptr) {
        return *m_history.saved();
    }
    // Played until edited.
    if (m_animation != nullptr && !m_history.modified() && !m_frame.isNull() && m_frame.size() == image().size()) {
        return m_frame;
    }
    return image();
}

void ImageEditor::trim()
{
    edit(images::trimmed(image()));
}

void ImageEditor::pad(qint32 left, qint32 top, qint32 right, qint32 bottom, const QColor &color)
{
    if (left > 0 || top > 0 || right > 0 || bottom > 0) {
        edit(images::padded(image(), QMargins{left, top, right, bottom}, color));
    }
}

void ImageEditor::redact(const QRect &area, bool pixelate)
{
    edit(images::redacted(image(), area, pixelate));
}

void ImageEditor::invert()
{
    edit(images::inverted(image()));
}

void ImageEditor::sharpen(qreal amount)
{
    edit(images::sharpened(image(), amount));
}

void ImageEditor::straighten(qreal degrees)
{
    if (std::abs(degrees) >= 0.01) {
        edit(images::straightened(image(), degrees));
    }
}

void ImageEditor::annotate(const QVariantList &marks)
{
    static const QStringList kinds{
        QStringLiteral("arrow"),
        QStringLiteral("box"),
        QStringLiteral("ellipse"),
        QStringLiteral("highlight"),
        QStringLiteral("text"),
    };
    QList<images::Mark> made;
    for (const QVariant &value : marks) {
        const QVariantMap mark{value.toMap()};
        const auto kind{kinds.indexOf(mark.value(QStringLiteral("kind")).toString())};
        if (kind < 0) {
            continue;
        }
        made.emplace_back(images::Mark{
            .text = mark.value(QStringLiteral("text")).toString(),
            .from = mark.value(QStringLiteral("from")).toPointF(),
            .to = mark.value(QStringLiteral("to")).toPointF(),
            .color = mark.value(QStringLiteral("color")).value<QColor>(),
            .size = mark.value(QStringLiteral("size")).toReal(),
            .kind = static_cast<images::Mark::Kind>(kind),
        });
    }
    if (!made.isEmpty()) {
        edit(images::annotated(image(), made));
    }
}

QColor ImageEditor::colorAt(const QPoint &point) const
{
    return image().valid(point) ? image().pixelColor(point) : QColor{};
}

void ImageEditor::copyText(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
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
    write(m_url, images::Output{.format = m_format, .scale = 1, .quality = 92}, &ImageEditor::saved);
}

void ImageEditor::exportTo(const QUrl &file, qint32 quality, qreal scale)
{
    const QByteArray format{images::formatFor(file.fileName())};
    if (format != "icns" && format != "ico" && !images::canWrite(format)) {
        emit exported(tr("Kode cannot write .%1 files.").arg(QString::fromLatin1(format)));
        return;
    }
    write(file, images::Output{.format = format, .scale = scale, .quality = quality}, &ImageEditor::exported);
}

void ImageEditor::estimate(const QString &format, qint32 quality, qreal scale)
{
    const quint64 ticket{++m_estimate};
    onWorker(
        this,
        [image = image(), output = images::Output{.format = format.toLatin1(), .scale = scale, .quality = quality}] {
            return images::written(image, output);
        },
        [ticket](ImageEditor &editor, std::expected<QByteArray, QString> bytes) {
            if (ticket == editor.m_estimate) {
                emit editor.estimated(bytes ? bytes->size() : -1, bytes ? QString{} : bytes.error());
            }
        }
    );
}

void ImageEditor::write(const QUrl &file, const images::Output &output, void (ImageEditor::*done)(const QString &))
{
    ++m_saving;
    emit savingChanged();
    const bool own{file == m_url};
    onWorker(
        this,
        [image = image(), output] { return images::written(image, output); },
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
                    // Written without what the file carried besides the image.
                    if (written && own) {
                        editor.m_fileSize = size;
                        editor.m_metadata = false;
                        emit editor.statusChanged();
                    }
                    finish(written ? QString{} : written.error());
                }
            );
        }
    );
}
