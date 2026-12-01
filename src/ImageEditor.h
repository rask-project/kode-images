#pragma once

#include "ImageOps.h"

#include <QObject>
#include <QSize>
#include <QUrl>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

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
    Q_PROPERTY(QSize size READ size NOTIFY imageChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY imageChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY imageChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY imageChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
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
    [[nodiscard]] QSize size() const { return image().size(); }
    [[nodiscard]] bool modified() const noexcept { return m_history.modified(); }
    [[nodiscard]] bool canUndo() const noexcept { return m_history.canUndo(); }
    [[nodiscard]] bool canRedo() const noexcept { return m_history.canRedo(); }
    [[nodiscard]] bool saving() const noexcept { return m_saving != 0; }
    [[nodiscard]] const QImage &image() const { return m_history.current(); }

    Q_INVOKABLE void rotate(qint32 quarterTurns);
    Q_INVOKABLE void flip(bool horizontally);
    Q_INVOKABLE void crop(const QRect &area);
    Q_INVOKABLE void resize(const QSize &size);
    // An image of the same size from QML (ItemGrabResult.image: the adjustments applied).
    Q_INVOKABLE void replace(const QVariant &image);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void reload();
    // Writes it over its file: saved(error).
    Q_INVOKABLE void save();
    // Writes it as `file`'s format there, leaving this one as it is: exported(error).
    Q_INVOKABLE void exportTo(const QUrl &file);

signals:
    void urlChanged();
    void statusChanged();
    void imageChanged();
    void savingChanged();
    void saved(const QString &error);
    void exported(const QString &error);

private:
    void read();
    void decoded(quint64 generation, const std::expected<images::Decoded, QString> &result);
    void edit(QImage image);
    // Encodes the image as `format` on a worker and writes it to `file`; `done` gets the error.
    void write(const QUrl &file, const QByteArray &format, void (ImageEditor::*done)(const QString &));
    void fail(const QString &error);

    images::History m_history;
    QUrl m_url;
    QString m_error;
    QByteArray m_format;
    qint64 m_frames{1};
    qint64 m_fileSize{0};
    // Reads in flight: a later one wins.
    quint64 m_generation{0};
    qint32 m_saving{0};
    Status m_status{Status::Empty};
};
