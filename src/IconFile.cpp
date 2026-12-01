#include "IconFile.h"

#include "SvgSource.h"

#include <QColorSpace>
#include <QColorTransform>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QSvgRenderer>

#include <algorithm>
#include <ranges>

namespace icons
{

namespace
{

constexpr qreal canvasPoints{1024};
// macOS's and iOS's rounded square, as ictool draws it on the whole canvas.
constexpr qreal cornerRatio{0.225};

QJsonObject member(const QJsonObject &object, const QString &key)
{
    return object.value(key).toObject();
}

// The object a value of (group, layer) lives in; empty when there is none.
std::optional<QJsonObject> holder(const QJsonObject &icon, qint32 group, qint32 layer)
{
    const QJsonArray groups(icon.value(QStringLiteral("groups")).toArray());
    if (group < 0 || group >= groups.size()) {
        return std::nullopt;
    }
    const QJsonObject owner{groups.at(group).toObject()};
    if (layer < 0) {
        return owner;
    }
    const QJsonArray layers(owner.value(QStringLiteral("layers")).toArray());
    if (layer >= layers.size()) {
        return std::nullopt;
    }
    return layers.at(layer).toObject();
}

void put(QJsonObject &object, const QString &key, const QJsonValue &value)
{
    if (value.isUndefined()) {
        object.remove(key);
        return;
    }
    object.insert(key, value);
}

// A key's line, `"key": value` as Qt writes it, as Icon Composer does: `"key" : value`, half the indentation.
QByteArray reindented(const QByteArray &line)
{
    const auto indent{static_cast<qsizetype>(std::ranges::find_if(line, [](char c) { return c != ' '; }) - line.begin())};
    QByteArray out{QByteArray(indent / 2, ' ') + line.sliced(indent)};
    if (out.size() > indent / 2 && out.at(indent / 2) == '"') {
        const qsizetype close{out.indexOf('"', (indent / 2) + 1)};
        if (close > 0 && out.sliced(close).startsWith("\": ")) {
            out.insert(close + 1, ' ');
        }
    }
    return out;
}

void drawLayer(QPainter &painter, const QJsonObject &layer, const QByteArray &bytes)
{
    const QJsonObject position{member(layer, QStringLiteral("position"))};
    const QJsonArray translation(position.value(QStringLiteral("translation-in-points")).toArray());
    const qreal scale{position.value(QStringLiteral("scale")).toDouble(1)};
    painter.save();
    painter.setOpacity(layer.value(QStringLiteral("opacity")).toDouble(1));
    painter.translate(translation.at(0).toDouble(), translation.at(1).toDouble());
    painter.scale(scale, scale);
    if (QSvgRenderer svg{svg::masked(QString::fromUtf8(bytes)).toUtf8()}; svg.isValid()) {
        const QSizeF size{svg.defaultSize()};
        svg.render(&painter, QRectF{QPointF{-size.width() / 2, -size.height() / 2}, size});
    } else if (const QImage image{QImage::fromData(bytes)}; !image.isNull()) {
        // A bitmap's pixels at its scale (a @2x image is half as many points).
        const qreal ratio{image.devicePixelRatio()};
        const QSizeF size{image.width() / ratio, image.height() / ratio};
        painter.drawImage(QRectF{QPointF{-size.width() / 2, -size.height() / 2}, size}, image);
    }
    painter.restore();
}

} // namespace

std::optional<QColor> color(const QString &text)
{
    const qsizetype colon{text.indexOf(u':')};
    if (colon < 0) {
        return std::nullopt;
    }
    const QString space{text.first(colon)};
    QList<qreal> parts;
    for (const QStringView part : QStringView{text}.sliced(colon + 1).split(u',')) {
        bool ok{false};
        parts.append(part.trimmed().toDouble(&ok));
        if (!ok) {
            return std::nullopt;
        }
    }
    if (space == QLatin1String("extended-gray") && parts.size() == 2) {
        return QColor::fromRgbF(
            static_cast<float>(parts[0]), static_cast<float>(parts[0]), static_cast<float>(parts[0]),
            static_cast<float>(parts[1])
        );
    }
    if (parts.size() != 4) {
        return std::nullopt;
    }
    const QColor given{QColor::fromRgbF(
        static_cast<float>(parts[0]), static_cast<float>(parts[1]), static_cast<float>(parts[2]),
        static_cast<float>(parts[3])
    )};
    if (space == QLatin1String("display-p3")) {
        return QColorSpace{QColorSpace::DisplayP3}.transformationToColorSpace(QColorSpace{QColorSpace::SRgb}).map(given);
    }
    if (space == QLatin1String("extended-srgb") || space == QLatin1String("srgb")) {
        return given;
    }
    return std::nullopt;
}

QString colorText(const QColor &color)
{
    const QColor rgb{color.toRgb()};
    return QStringLiteral("extended-srgb:%1,%2,%3,%4")
        .arg(rgb.redF(), 0, 'f', 5)
        .arg(rgb.greenF(), 0, 'f', 5)
        .arg(rgb.blueF(), 0, 'f', 5)
        .arg(rgb.alphaF(), 0, 'f', 5);
}

QStringList renditions()
{
    return {
        QStringLiteral("Default"),    QStringLiteral("Dark"),        QStringLiteral("ClearLight"),
        QStringLiteral("ClearDark"),  QStringLiteral("TintedLight"), QStringLiteral("TintedDark"),
    };
}

QString ictool()
{
    static const QString found{[] {
        const QString inApp{QStringLiteral("/Contents/Applications/Icon Composer.app/Contents/Executables/ictool")};
        QStringList candidates;
        QProcess select;
        select.start(QStringLiteral("/usr/bin/xcode-select"), {QStringLiteral("-p")});
        if (select.waitForFinished(3000) && select.exitCode() == 0) {
            // …/Xcode.app/Contents/Developer
            const QString developer{QString::fromLocal8Bit(select.readAllStandardOutput()).trimmed()};
            candidates.append(developer.section(u'/', 0, -3) + inApp);
        }
        candidates.append(QStringLiteral("/Applications/Xcode.app") + inApp);
        candidates.append(QStringLiteral("/Applications/Xcode-beta.app") + inApp);
        candidates.append(QStringLiteral("/Applications/Icon Composer.app/Contents/Executables/ictool"));
        const auto executable{std::ranges::find_if(candidates, [](const QString &path) {
            return QFileInfo{path}.isExecutable();
        })};
        return executable != candidates.end() ? *executable : QString{};
    }()};
    return found;
}

Fill fill(const QJsonObject &icon)
{
    const QJsonValue given{icon.value(QStringLiteral("fill"))};
    if (!given.isObject()) {
        return {};
    }
    const QJsonObject object{given.toObject()};
    for (const QString &kind : {automaticGradient, solid}) {
        if (const std::optional<QColor> found{color(object.value(kind).toString())}) {
            return {.kind = kind, .color = *found};
        }
    }
    return {.kind = object.keys().value(0), .color = {}};
}

void setFill(QJsonObject &icon, const QString &kind, const QColor &color)
{
    if (kind.isEmpty()) {
        icon.remove(QStringLiteral("fill"));
        return;
    }
    icon.insert(QStringLiteral("fill"), QJsonObject{{kind, colorText(color)}});
}

QJsonValue value(const QJsonObject &icon, qint32 group, qint32 layer, const QString &key)
{
    const std::optional<QJsonObject> object{holder(icon, group, layer)};
    if (!object) {
        return QJsonValue::Undefined;
    }
    const qsizetype dot{key.indexOf(u'.')};
    if (dot < 0) {
        return object->value(key);
    }
    return member(*object, key.first(dot)).value(key.sliced(dot + 1));
}

bool setValue(QJsonObject &icon, qint32 group, qint32 layer, const QString &key, const QJsonValue &value)
{
    std::optional<QJsonObject> object{holder(icon, group, layer)};
    if (!object) {
        return false;
    }
    if (const qsizetype dot{key.indexOf(u'.')}; dot < 0) {
        put(*object, key, value);
    } else {
        QJsonObject inner{member(*object, key.first(dot))};
        put(inner, key.sliced(dot + 1), value);
        object->insert(key.first(dot), inner);
    }
    QJsonArray groups(icon.value(QStringLiteral("groups")).toArray());
    if (layer < 0) {
        groups.replace(group, *object);
    } else {
        QJsonObject owner{groups.at(group).toObject()};
        QJsonArray layers(owner.value(QStringLiteral("layers")).toArray());
        layers.replace(layer, *object);
        owner.insert(QStringLiteral("layers"), layers);
        groups.replace(group, owner);
    }
    icon.insert(QStringLiteral("groups"), groups);
    return true;
}

QByteArray written(const QJsonObject &icon)
{
    const QByteArray indented{QJsonDocument{icon}.toJson(QJsonDocument::Indented)};
    QByteArray out;
    out.reserve(indented.size());
    for (const QByteArray &line : indented.split('\n')) {
        if (!line.isEmpty()) {
            out += reindented(line);
            out += '\n';
        }
    }
    out.chop(1);
    return out;
}

QImage composed(const QJsonObject &icon, const QHash<QString, QByteArray> &assets, qint32 size, Shape shape)
{
    QImage image{size, size, QImage::Format_ARGB32_Premultiplied};
    image.fill(Qt::transparent);
    QPainter painter{&image};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath outline;
    const QRectF bounds{0, 0, static_cast<qreal>(size), static_cast<qreal>(size)};
    if (shape == Shape::Circle) {
        outline.addEllipse(bounds);
    } else {
        outline.addRoundedRect(bounds, size * cornerRatio, size * cornerRatio);
    }
    painter.setClipPath(outline);
    const Fill background{fill(icon)};
    if (background.kind == automaticGradient) {
        QLinearGradient gradient{0, 0, 0, static_cast<qreal>(size)};
        gradient.setColorAt(0, background.color.lighter(112));
        gradient.setColorAt(1, background.color);
        painter.fillRect(bounds, gradient);
    } else {
        painter.fillRect(bounds, background.color.isValid() ? background.color : QColor{Qt::white});
    }
    painter.translate(size / 2.0, size / 2.0);
    painter.scale(size / canvasPoints, size / canvasPoints);
    // The first group, and a group's first layer, are on top: drawn last.
    const QJsonArray groups(icon.value(QStringLiteral("groups")).toArray());
    for (const auto &groupValue : groups | std::views::reverse) {
        const QJsonObject group{groupValue.toObject()};
        if (group.value(QStringLiteral("hidden")).toBool()) {
            continue;
        }
        const QJsonArray layers(group.value(QStringLiteral("layers")).toArray());
        painter.setOpacity(group.value(QStringLiteral("opacity")).toDouble(1));
        for (const auto &layerValue : layers | std::views::reverse) {
            const QJsonObject layer{layerValue.toObject()};
            const QString name{layer.value(QStringLiteral("image-name")).toString()};
            if (!layer.value(QStringLiteral("hidden")).toBool() && assets.contains(name)) {
                drawLayer(painter, layer, assets.value(name));
            }
        }
    }
    return image;
}

} // namespace icons
