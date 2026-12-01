#include "ImageOps.h"

#include "ImageTools.h"

#include <QBuffer>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QTransform>

#include <algorithm>
#include <numeric>
#include <utility>

namespace images
{

namespace
{

// Megabytes Qt may allocate for one image (its default is 256).
constexpr qint32 allocationLimit{1024};

} // namespace

std::expected<Decoded, QString> decode(const QByteArray &bytes)
{
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader{&buffer};
    reader.setAutoTransform(true);
    reader.setAllocationLimit(allocationLimit);
    Decoded decoded{
        .image = {},
        .format = reader.format(),
        .frames = std::max(1, reader.imageCount()),
        .metadata = hasMetadata(bytes),
    };
    if (!reader.read(&decoded.image)) {
        return std::unexpected{reader.errorString()};
    }
    return decoded;
}

std::expected<QByteArray, QString> encode(const QImage &image, const QByteArray &format, qint32 quality)
{
    // Not asked of QImageWriter: one made for a format it lacks breaks the process.
    if (!canWrite(format)) {
        return std::unexpected{QStringLiteral("No writer for %1 images.").arg(QString::fromLatin1(format))};
    }
    QImage written{image};
    if (format == "jpeg" && image.hasAlphaChannel()) {
        written = QImage{image.size(), QImage::Format_RGB32};
        written.setDevicePixelRatio(image.devicePixelRatio());
        written.fill(Qt::white);
        QPainter painter{&written};
        painter.drawImage(0, 0, image);
    }
    QByteArray bytes;
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer{&buffer, format};
    if (format == "jpeg" || format == "webp" || format == "heic") {
        writer.setQuality(quality);
    }
    if (!writer.write(written)) {
        return std::unexpected{writer.errorString()};
    }
    return bytes;
}

QByteArray formatFor(const QString &fileName)
{
    const QByteArray suffix{fileName.section(u'.', -1).toLower().toLatin1()};
    if (suffix == "jpg" || suffix == "jpe") {
        return "jpeg";
    }
    if (suffix == "tif") {
        return "tiff";
    }
    if (suffix == "heif") {
        return "heic";
    }
    return suffix;
}

bool canWrite(const QByteArray &format)
{
    return format != "svg" && format != "svgz" && QImageWriter::supportedImageFormats().contains(format);
}

QImage rotated(const QImage &image, qint32 quarterTurns)
{
    const qint32 turns{((quarterTurns % 4) + 4) % 4};
    if (turns == 0) {
        return image;
    }
    return image.transformed(QTransform{}.rotate(90.0 * turns));
}

QImage flipped(const QImage &image, bool horizontally)
{
    return image.flipped(horizontally ? Qt::Horizontal : Qt::Vertical);
}

QImage cropped(const QImage &image, const QRect &area)
{
    const QRect inside{area.intersected(image.rect())};
    return inside.isEmpty() ? image : image.copy(inside);
}

QImage resized(const QImage &image, const QSize &size)
{
    if (size.isEmpty() || size == image.size()) {
        return image;
    }
    return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

void History::reset(QImage image)
{
    m_states.clear();
    m_states.emplace_back(std::move(image));
    m_index = 0;
    m_saved = 0;
}

void History::push(QImage image)
{
    m_states.resize(m_index + 1);
    if (m_saved > m_index) {
        m_saved = -1;
    }
    m_states.emplace_back(std::move(image));
    ++m_index;
    const auto bytes{[this] {
        return std::accumulate(m_states.cbegin(), m_states.cend(), qint64{0}, [](qint64 sum, const QImage &state) {
            return sum + state.sizeInBytes();
        });
    }};
    while (m_index > 0 && bytes() > m_budget) {
        m_states.removeFirst();
        --m_index;
        m_saved = m_saved > 0 ? m_saved - 1 : -1;
    }
}

const QImage *History::saved() const
{
    return m_saved >= 0 ? &m_states.at(m_saved) : nullptr;
}

const QImage &History::current() const
{
    static const QImage none;
    return m_index >= 0 ? m_states.at(m_index) : none;
}

void History::undo()
{
    if (canUndo()) {
        --m_index;
    }
}

void History::redo()
{
    if (canRedo()) {
        ++m_index;
    }
}

void History::revert()
{
    if (m_saved >= 0 && modified()) {
        push(m_states.at(m_saved));
        m_saved = m_index;
    }
}

} // namespace images
