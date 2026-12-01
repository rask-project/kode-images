#pragma once

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <optional>

// Icon Composer's documents (.icon: a package of icon.json and Assets/), apart
// from Kode (the tests' reach): colors, values by group and layer, the JSON as
// Icon Composer writes it, and an approximation of the icon where Apple's
// renderer (ictool, with Xcode) is missing.
namespace icons
{

// The fill's kinds this editor offers; anything else is kept as it is.
inline const QString automaticGradient{QStringLiteral("automatic-gradient")};
inline const QString solid{QStringLiteral("solid")};

// "extended-srgb:r,g,b,a", "srgb:…", "display-p3:…" or "extended-gray:w,a".
[[nodiscard]] std::optional<QColor> color(const QString &text);
[[nodiscard]] QString colorText(const QColor &color);

// What ictool renders: Default, Dark, ClearLight, ClearDark, TintedLight, TintedDark.
[[nodiscard]] QStringList renditions();
// Icon Composer's ictool (in Xcode, or Icon Composer on its own); empty without it.
[[nodiscard]] QString ictool();

struct Fill {
    // automaticGradient, solid, another kind (kept), or empty: the system's.
    QString kind;
    QColor color;
};
[[nodiscard]] Fill fill(const QJsonObject &icon);
void setFill(QJsonObject &icon, const QString &kind, const QColor &color);

// A group's value (layer < 0) or a layer's, by key: "hidden", or one level in ("shadow.opacity").
[[nodiscard]] QJsonValue value(const QJsonObject &icon, qint32 group, qint32 layer, const QString &key);
// False when there is no such group or layer. An undefined value removes the key.
bool setValue(QJsonObject &icon, qint32 group, qint32 layer, const QString &key, const QJsonValue &value);

// As Icon Composer writes it: keys sorted, two spaces, "key" : value.
[[nodiscard]] QByteArray written(const QJsonObject &icon);

enum class Shape : quint8 { Square, Circle };
// The layers over the fill, as their positions say, in the icon's shape: no glass, shadows nor lighting.
[[nodiscard]] QImage composed(
    const QJsonObject &icon, const QHash<QString, QByteArray> &assets, qint32 size, Shape shape = Shape::Square
);

} // namespace icons
