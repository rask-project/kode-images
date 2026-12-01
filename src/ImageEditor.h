#pragma once

#include "ImageOps.h"
#include "ImageTools.h"

#include <QBuffer>
#include <QMovie>
#include <QObject>
#include <QSize>
#include <QUrl>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// An image file being viewed and edited: read and written through Kode's
// Files (here or on a host), decoded and encoded on a worker; the edits
// each one undo step.
class ImageEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    // "PNG", "JPEG"…; how many frames (an animation shows its first); the file's bytes.
    Q_PROPERTY(QString format READ format NOTIFY statusChanged)
    Q_PROPERTY(qint64 frames READ frames NOTIFY statusChanged)
    Q_PROPERTY(qint64 fileSize READ fileSize NOTIFY statusChanged)
    // Saving writes its own format (not SVG, GIF…: export instead).
    Q_PROPERTY(bool writable READ writable NOTIFY statusChanged)
    // What shows: what was saved while comparing.
    Q_PROPERTY(QSize size READ size NOTIFY shownChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY imageChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY imageChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY imageChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    // The file carries EXIF or XMP (a camera, a place), which saving leaves out.
    Q_PROPERTY(bool metadata READ metadata NOTIFY statusChanged)
    // What was saved shows instead, while held (Compare).
    Q_PROPERTY(bool comparing READ comparing WRITE setComparing NOTIFY shownChanged)
    // An animation plays until it is edited.
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
public:
    enum class Status : quint8 {
        Empty,
        Loading,
        Ready,
        Failed
    };
    Q_ENUM(Status)

    explicit ImageEditor(QObject *parent = nullptr);

    [[nodiscard]] QUrl url() const { return m_url; }
    void setUrl(const QUrl &url);
    [[nodiscard]] Status status() const noexcept { return m_status; }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QString format() const { return QString::fromLatin1(m_format).toUpper(); }
    [[nodiscard]] qint64 frames() const noexcept { return m_frames; }
    [[nodiscard]] qint64 fileSize() const noexcept { return m_fileSize; }
    [[nodiscard]] bool writable() const { return images::canWrite(m_format); }
    [[nodiscard]] QSize size() const { return shown().size(); }
    [[nodiscard]] bool modified() const noexcept { return m_history.modified(); }
    [[nodiscard]] bool canUndo() const noexcept { return m_history.canUndo(); }
    [[nodiscard]] bool canRedo() const noexcept { return m_history.canRedo(); }
    [[nodiscard]] bool saving() const noexcept { return m_saving != 0; }
    [[nodiscard]] const QImage &image() const { return m_history.current(); }
    [[nodiscard]] bool metadata() const noexcept { return m_metadata; }
    [[nodiscard]] bool comparing() const noexcept { return m_comparing; }
    void setComparing(bool comparing);
    [[nodiscard]] bool playing() const noexcept { return m_playing; }
    void setPlaying(bool playing);
    // What the canvas draws: the image, what was saved while comparing, an animation's frame.
    [[nodiscard]] const QImage &shown() const;

    Q_INVOKABLE void rotate(qint32 quarterTurns);
    Q_INVOKABLE void flip(bool horizontally);
    Q_INVOKABLE void crop(const QRect &area);
    Q_INVOKABLE void resize(const QSize &size);
    // An image of the same size from QML (ItemGrabResult.image: the adjustments applied).
    Q_INVOKABLE void replace(const QVariant &image);
    // The tools (each one undo step): borders away, margins of `color`, a part made unreadable, colors inverted,
    // edges brought out, turned by `degrees` to level it, marks drawn ({kind, from, to, color, size, text}).
    Q_INVOKABLE void trim();
    Q_INVOKABLE void pad(qint32 left, qint32 top, qint32 right, qint32 bottom, const QColor &color);
    Q_INVOKABLE void redact(const QRect &area, bool pixelate);
    Q_INVOKABLE void invert();
    Q_INVOKABLE void sharpen(qreal amount);
    Q_INVOKABLE void straighten(qreal degrees);
    Q_INVOKABLE void annotate(const QVariantList &marks);
    // What straighten(`degrees`) keeps of the image, in its pixels.
    Q_INVOKABLE [[nodiscard]] QRectF straightenedArea(qreal degrees) const
    {
        return images::straightenedArea(QSizeF{image().size()}, degrees);
    }
    // The color of the pixel at `point`; invalid outside.
    Q_INVOKABLE [[nodiscard]] QColor colorAt(const QPoint &point) const;
    Q_INVOKABLE void copyText(const QString &text) const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void reload();
    // Writes it over its file: saved(error).
    Q_INVOKABLE void save();
    // Writes it as `file`'s format there (.icns, .ico: an icon of every size), at `scale`, `quality` for a lossy
    // format, leaving this one as it is: exported(error).
    Q_INVOKABLE void exportTo(const QUrl &file, qint32 quality = 92, qreal scale = 1);
    // How large that would be (`format`: "png"…): estimated(bytes, error).
    Q_INVOKABLE void estimate(const QString &format, qint32 quality, qreal scale);

signals:
    void urlChanged();
    void statusChanged();
    void imageChanged();
    void savingChanged();
    void saved(const QString &error);
    void exported(const QString &error);
    void estimated(qint64 bytes, const QString &error);
    void shownChanged();
    void playingChanged();

private:
    void read();
    void decoded(quint64 generation, const std::expected<images::Decoded, QString> &result, QByteArray bytes);
    void edit(QImage image);
    // Encodes the image as `format` on a worker and writes it to `file`; `done` gets the error.
    void write(const QUrl &file, const images::Output &output, void (ImageEditor::*done)(const QString &));
    // An animation's bytes played (frames > 1), until it is edited.
    void animate(QByteArray bytes);
    void fail(const QString &error);

    images::History m_history;
    QImage m_frame;
    QByteArray m_animationBytes;
    std::unique_ptr<QBuffer> m_animationBuffer;
    std::unique_ptr<QMovie> m_animation;
    QUrl m_url;
    QString m_error;
    QByteArray m_format;
    qint64 m_frames{1};
    qint64 m_fileSize{0};
    // Reads in flight: a later one wins; estimates likewise.
    quint64 m_generation{0};
    quint64 m_estimate{0};
    qint32 m_saving{0};
    Status m_status{Status::Empty};
    bool m_metadata{false};
    bool m_comparing{false};
    bool m_playing{true};
};
