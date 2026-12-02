#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>

#include <expected>

// What the editor does to an image, apart from Kode (the tests' reach).
namespace images
{

struct Decoded {
    QImage image;
    // Qt's name of its format: "png", "jpeg"…
    QByteArray format;
    // More than one: animated; the first is shown.
    qint64 frames{1};
    // EXIF or XMP, which saving leaves out.
    bool metadata{false};
};

// `bytes` decoded (its EXIF orientation applied); why not.
[[nodiscard]] std::expected<Decoded, QString> decode(const QByteArray &bytes);
// `image` in `format` (a JPEG's transparency over white); why not.
[[nodiscard]] std::expected<QByteArray, QString> encode(const QImage &image, const QByteArray &format, qint32 quality = 92);
// Qt's name of the format a file's extension asks for ("jpg": "jpeg").
[[nodiscard]] QByteArray formatFor(const QString &fileName);
// Kode can write it back (not SVG, GIF…).
[[nodiscard]] bool canWrite(const QByteArray &format);

// Turned by quarter turns, clockwise for positive ones.
[[nodiscard]] QImage rotated(const QImage &image, qint32 quarterTurns);
[[nodiscard]] QImage flipped(const QImage &image, bool horizontally);
// The part of `area` inside it; itself when none.
[[nodiscard]] QImage cropped(const QImage &image, const QRect &area);
[[nodiscard]] QImage resized(const QImage &image, const QSize &size);
// `factor` times smaller (each pixel the average of a block), premultiplied:
// read line by line, without a copy of the whole image (a texture of a large photo).
[[nodiscard]] QImage reduced(const QImage &image, qint32 factor);

// Undo and redo over whole images, the oldest dropped past `budget` bytes
// (the last step kept whatever its size).
class History
{
public:
    explicit History(qint64 budget) : m_budget{budget} {}

    // A new image: no history, saved.
    void reset(QImage image);
    void push(QImage image);
    [[nodiscard]] const QImage &current() const;
    [[nodiscard]] bool canUndo() const noexcept { return m_index > 0; }
    [[nodiscard]] bool canRedo() const noexcept { return m_index + 1 < m_states.size(); }
    void undo();
    void redo();
    // Back to what was saved (or read), as one more step.
    void revert();
    [[nodiscard]] bool modified() const noexcept { return m_index != m_saved; }
    // What was saved (or read); null once dropped past the budget.
    [[nodiscard]] const QImage *saved() const;
    void markSaved() noexcept { m_saved = m_index; }

private:
    QList<QImage> m_states;
    qint64 m_budget{0};
    qsizetype m_index{-1};
    // -1: dropped past the budget.
    qsizetype m_saved{-1};
};

} // namespace images
