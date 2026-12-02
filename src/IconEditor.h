#pragma once

#include "IconFile.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// An Icon Composer document (.icon) being viewed and edited: icon.json and
// its Assets read through Kode's Files (here or on a host) into a copy on
// this Mac, which Apple's ictool renders in each appearance (else an
// approximation); its values edited, each edit one undo step; saving writes
// icon.json back. The layers' images are edited as files of their own.
class IconEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    // Each group: {name, hidden, opacity, shadow: {kind, opacity}, translucency: {enabled, value}, specular,
    // layers: [{name, image, hidden, glass, opacity}]}; the first is on top.
    Q_PROPERTY(QVariantList groups READ groups NOTIFY iconChanged)
    Q_PROPERTY(QString fillKind READ fillKind NOTIFY iconChanged)
    Q_PROPERTY(QColor fillColor READ fillColor NOTIFY iconChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY iconChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY iconChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY iconChanged)
    // What is rendered: "macOS", "iOS" or "watchOS"; the renditions wanted (icons::renditions()).
    Q_PROPERTY(QString platform READ platform WRITE setPlatform NOTIFY platformChanged)
    Q_PROPERTY(QStringList wanted READ wanted WRITE setWanted NOTIFY wantedChanged)
    // Each rendition rendered: its image's URL (a file of the copy).
    Q_PROPERTY(QVariantMap previews READ previews NOTIFY previewsChanged)
    // Apple's renderer is there (Xcode's Icon Composer): without it, an approximation.
    Q_PROPERTY(bool exact READ exact CONSTANT)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
public:
    enum class Status : quint8 {
        Empty,
        Loading,
        Ready,
        Failed
    };
    Q_ENUM(Status)

    explicit IconEditor(QObject *parent = nullptr);
    ~IconEditor() override;
    Q_DISABLE_COPY_MOVE(IconEditor)

    [[nodiscard]] QUrl url() const { return m_url; }
    void setUrl(const QUrl &url);
    [[nodiscard]] Status status() const noexcept { return m_status; }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QVariantList groups() const;
    [[nodiscard]] QString fillKind() const { return icons::fill(icon()).kind; }
    [[nodiscard]] QColor fillColor() const { return icons::fill(icon()).color; }
    [[nodiscard]] bool modified() const noexcept { return m_at != m_saved; }
    [[nodiscard]] bool canUndo() const noexcept { return m_at > 0; }
    [[nodiscard]] bool canRedo() const noexcept { return m_at + 1 < m_history.size(); }
    [[nodiscard]] QString platform() const { return m_platform; }
    void setPlatform(const QString &platform);
    [[nodiscard]] QStringList wanted() const { return m_wanted; }
    void setWanted(const QStringList &wanted);
    [[nodiscard]] QVariantMap previews() const { return m_previews; }
    [[nodiscard]] static bool exact() { return !icons::ictool().isEmpty(); }
    [[nodiscard]] bool saving() const noexcept { return m_saving; }

    // A group's value (layer -1) or a layer's: "hidden", "glass", "opacity", "shadow.kind"…; undefined removes it.
    Q_INVOKABLE void setValue(qint32 group, qint32 layer, const QString &key, const QVariant &value);
    // kind: icons::automaticGradient, icons::solid, or empty for the system's.
    Q_INVOKABLE void setFill(const QString &kind, const QColor &color);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void revert();
    // Ends with saved().
    Q_INVOKABLE void save();
    // A layer's image, as a file of the package (to open it in Kode).
    Q_INVOKABLE [[nodiscard]] QUrl assetUrl(const QString &image) const;
    // The package's images read again (one of them was saved in Kode).
    Q_INVOKABLE void reloadAssets();
    // A rendition as a PNG of `size` pixels, written to `file`; ends with exported().
    Q_INVOKABLE void exportPng(const QUrl &file, const QString &rendition, qint32 size);

signals:
    void urlChanged();
    void statusChanged();
    void iconChanged();
    void platformChanged();
    void wantedChanged();
    void previewsChanged();
    void savingChanged();
    void saved(const QString &error);
    void exported(const QString &error);

private:
    [[nodiscard]] QJsonObject icon() const { return m_history.value(m_at); }
    void load();
    void readAssets(quint64 generation);
    // The last image arrived: the copy made, then rendered.
    void assetsRead();
    void fail(const QString &error);
    void push(QJsonObject icon);
    // The copy brought up to date, then rendered (soon: edits come in bursts).
    void scheduleRender();
    void render();
    // The renditions waiting, a few at a time (each ictool is a large process).
    void renderQueued();
    void renderOne(const QString &rendition, const QString &output, qint32 pixels, quint64 generation);
    [[nodiscard]] QString copyPath() const;
    [[nodiscard]] bool writeCopy() const;

    QUrl m_url;
    QString m_error;
    QString m_platform{QStringLiteral("macOS")};
    QStringList m_wanted{QStringLiteral("Default")};
    QVariantMap m_previews;
    // The icon at each step, the current one at m_at; m_saved: the one in the file.
    QList<QJsonObject> m_history;
    QHash<QString, QByteArray> m_assets;
    // Renditions waiting for an ictool: each one's name and output.
    QList<std::pair<QString, QString>> m_queue;
    std::unique_ptr<QTemporaryDir> m_copy;
    QTimer m_renderTimer;
    qsizetype m_at{0};
    qsizetype m_saved{0};
    // Images still being read.
    qsizetype m_pending{0};
    // ictools running.
    qsizetype m_running{0};
    // Bumped by each load and render: older answers are dropped.
    quint64 m_generation{0};
    quint64 m_rendered{0};
    Status m_status{Status::Empty};
    bool m_saving{false};
};
