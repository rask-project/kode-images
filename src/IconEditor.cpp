#include "IconEditor.h"

#include <Kode/Sdk/Files.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>

#include <memory>
#include <ranges>

namespace
{

constexpr qsizetype historyLimit{200};
constexpr qint32 renderDelay{60};
// One rendition fills the split; several share it.
constexpr qint32 alonePixels{1024};
constexpr qint32 sharedPixels{512};
// ictools at once: six renditions each in its own would take that many large processes.
constexpr qsizetype renderingAtOnce{2};

QUrl child(const QUrl &folder, const QString &name)
{
    QUrl url{folder};
    url.setPath(folder.path() + u'/' + name);
    return url;
}

QVariantMap layerMap(const QJsonObject &layer)
{
    return {
        {QStringLiteral("name"), layer.value(QStringLiteral("name")).toString()},
        {QStringLiteral("image"), layer.value(QStringLiteral("image-name")).toString()},
        {QStringLiteral("hidden"), layer.value(QStringLiteral("hidden")).toBool()},
        {QStringLiteral("glass"), layer.value(QStringLiteral("glass")).toBool(true)},
        {QStringLiteral("opacity"), layer.value(QStringLiteral("opacity")).toDouble(1)},
    };
}

QVariantMap groupMap(const QJsonObject &group)
{
    const QJsonObject shadow{group.value(QStringLiteral("shadow")).toObject()};
    const QJsonObject translucency{group.value(QStringLiteral("translucency")).toObject()};
    QVariantList layers;
    for (const auto &layer : group.value(QStringLiteral("layers")).toArray()) {
        layers.append(layerMap(layer.toObject()));
    }
    return {
        {QStringLiteral("name"), group.value(QStringLiteral("name")).toString()},
        {QStringLiteral("hidden"), group.value(QStringLiteral("hidden")).toBool()},
        {QStringLiteral("opacity"), group.value(QStringLiteral("opacity")).toDouble(1)},
        {QStringLiteral("shadowKind"), shadow.value(QStringLiteral("kind")).toString(QStringLiteral("neutral"))},
        {QStringLiteral("shadowOpacity"), shadow.value(QStringLiteral("opacity")).toDouble(0.5)},
        {QStringLiteral("translucent"), translucency.value(QStringLiteral("enabled")).toBool()},
        {QStringLiteral("translucency"), translucency.value(QStringLiteral("value")).toDouble(0.5)},
        {QStringLiteral("specular"), group.value(QStringLiteral("specular")).toBool(true)},
        {QStringLiteral("layers"), layers},
    };
}

} // namespace

IconEditor::IconEditor(QObject *parent) : QObject{parent}
{
    m_renderTimer.setSingleShot(true);
    m_renderTimer.setInterval(renderDelay);
    connect(&m_renderTimer, &QTimer::timeout, this, &IconEditor::render);
}

IconEditor::~IconEditor() = default;

void IconEditor::setUrl(const QUrl &url)
{
    if (m_url == url) {
        return;
    }
    m_url = url;
    emit urlChanged();
    load();
}

QVariantList IconEditor::groups() const
{
    QVariantList list;
    for (const auto &group : icon().value(QStringLiteral("groups")).toArray()) {
        list.append(groupMap(group.toObject()));
    }
    return list;
}

void IconEditor::setPlatform(const QString &platform)
{
    if (m_platform == platform) {
        return;
    }
    m_platform = platform;
    emit platformChanged();
    scheduleRender();
}

void IconEditor::setWanted(const QStringList &wanted)
{
    if (m_wanted == wanted) {
        return;
    }
    m_wanted = wanted;
    emit wantedChanged();
    scheduleRender();
}

void IconEditor::load()
{
    const quint64 generation{++m_generation};
    m_history.clear();
    m_at = 0;
    m_saved = 0;
    m_assets.clear();
    m_previews.clear();
    m_copy.reset();
    emit previewsChanged();
    if (m_url.isEmpty()) {
        m_status = Status::Empty;
        emit statusChanged();
        emit iconChanged();
        return;
    }
    m_status = Status::Loading;
    emit statusChanged();
    kode::sdk::Files::read(
        child(m_url, QStringLiteral("icon.json")), this,
        [this, generation](std::expected<QByteArray, QString> bytes) {
            if (generation != m_generation) {
                return;
            }
            if (!bytes) {
                fail(bytes.error());
                return;
            }
            QJsonParseError error{};
            const QJsonDocument document{QJsonDocument::fromJson(*bytes, &error)};
            if (!document.isObject()) {
                fail(tr("icon.json cannot be read: %1").arg(error.errorString()));
                return;
            }
            m_history = {document.object()};
            emit iconChanged();
            readAssets(generation);
        }
    );
}

void IconEditor::readAssets(quint64 generation)
{
    const QUrl folder{child(m_url, QStringLiteral("Assets"))};
    kode::sdk::Files::list(
        folder, this, [this, generation, folder](std::expected<QList<kode::sdk::FileEntry>, QString> entries) {
            if (generation != m_generation) {
                return;
            }
            const QList<kode::sdk::FileEntry> files{
                entries ? (*entries | std::views::filter([](const kode::sdk::FileEntry &entry) {
                    return !entry.folder();
                }) | std::ranges::to<QList>())
                        : QList<kode::sdk::FileEntry>{}
            };
            m_pending = files.size();
            if (files.isEmpty()) {
                assetsRead();
                return;
            }
            for (const kode::sdk::FileEntry &entry : files) {
                kode::sdk::Files::read(
                    child(folder, entry.name), this,
                    [this, generation, name = entry.name](std::expected<QByteArray, QString> bytes) {
                        if (generation != m_generation) {
                            return;
                        }
                        if (bytes) {
                            m_assets.insert(name, *bytes);
                        }
                        if (--m_pending == 0) {
                            assetsRead();
                        }
                    }
                );
            }
        }
    );
}

void IconEditor::assetsRead()
{
    m_copy = std::make_unique<QTemporaryDir>();
    if (!m_copy->isValid() || !writeCopy()) {
        fail(tr("A copy of the icon cannot be made to render it."));
        return;
    }
    m_status = Status::Ready;
    emit statusChanged();
    render();
}

void IconEditor::fail(const QString &error)
{
    m_error = error;
    m_status = Status::Failed;
    emit statusChanged();
}

QString IconEditor::copyPath() const
{
    return m_copy ? m_copy->filePath(m_url.fileName()) : QString{};
}

bool IconEditor::writeCopy() const
{
    const QDir package{copyPath()};
    if (copyPath().isEmpty() || !package.mkpath(QStringLiteral("Assets"))) {
        return false;
    }
    QFile json{package.filePath(QStringLiteral("icon.json"))};
    if (!json.open(QIODevice::WriteOnly | QIODevice::Truncate) || json.write(icons::written(icon())) < 0) {
        return false;
    }
    return std::ranges::all_of(m_assets.asKeyValueRange(), [&package](const auto &asset) {
        QFile file{package.filePath(QStringLiteral("Assets/") + asset.first)};
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(asset.second) >= 0;
    });
}

void IconEditor::scheduleRender()
{
    if (m_status == Status::Ready) {
        m_renderTimer.start();
    }
}

void IconEditor::render()
{
    if (m_status != Status::Ready || !writeCopy()) {
        return;
    }
    const quint64 generation{++m_rendered};
    // An older render's renditions are not wanted any more.
    m_queue.clear();
    for (const QString &rendition : m_wanted) {
        m_queue.emplace_back(
            rendition,
            QDir{m_copy->path()}.filePath(QStringLiteral("render-%1-%2.png").arg(generation).arg(rendition))
        );
    }
    renderQueued();
}

void IconEditor::renderQueued()
{
    const qint32 pixels{m_wanted.size() > 1 ? sharedPixels : alonePixels};
    while (m_running < renderingAtOnce && !m_queue.isEmpty()) {
        const auto [rendition, output]{m_queue.takeFirst()};
        renderOne(rendition, output, pixels, m_rendered);
    }
}

void IconEditor::renderOne(const QString &rendition, const QString &output, qint32 pixels, quint64 generation)
{
    const auto shown{[this, rendition, output, generation]() {
        if (generation != m_rendered || !QFile::exists(output)) {
            QFile::remove(output);
            return;
        }
        if (const QUrl before{m_previews.value(rendition).toUrl()}; before.isLocalFile()) {
            QFile::remove(before.toLocalFile());
        }
        m_previews.insert(rendition, QUrl::fromLocalFile(output));
        emit previewsChanged();
    }};
    const QString tool{icons::ictool()};
    if (tool.isEmpty()) {
        const icons::Shape shape{m_platform == QLatin1String("watchOS") ? icons::Shape::Circle : icons::Shape::Square};
        icons::composed(icon(), m_assets, pixels, shape).save(output);
        shown();
        return;
    }
    auto *const process{std::make_unique<QProcess>(this).release()};
    ++m_running;
    connect(process, &QProcess::finished, this, [this, process, shown](qint32 code, QProcess::ExitStatus status) {
        process->deleteLater();
        --m_running;
        if (code == 0 && status == QProcess::NormalExit) {
            shown();
        }
        renderQueued();
    });
    // Not started: no finished() comes.
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) {
            return;
        }
        process->deleteLater();
        --m_running;
        renderQueued();
    });
    process->start(
        tool,
        {copyPath(), QStringLiteral("--export-image"), QStringLiteral("--output-file"), output,
         QStringLiteral("--platform"), m_platform, QStringLiteral("--rendition"), rendition, QStringLiteral("--width"),
         QString::number(pixels / 2), QStringLiteral("--height"), QString::number(pixels / 2),
         QStringLiteral("--scale"), QStringLiteral("2")}
    );
}

void IconEditor::push(QJsonObject icon)
{
    if (icon == this->icon()) {
        return;
    }
    m_history.resize(m_at + 1);
    m_history.append(std::move(icon));
    ++m_at;
    if (m_history.size() > historyLimit) {
        m_history.removeFirst();
        --m_at;
        --m_saved;
    }
    emit iconChanged();
    scheduleRender();
}

void IconEditor::setValue(qint32 group, qint32 layer, const QString &key, const QVariant &value)
{
    QJsonObject changed{icon()};
    if (icons::setValue(changed, group, layer, key, value.isValid() ? QJsonValue::fromVariant(value) : QJsonValue{QJsonValue::Undefined})) {
        push(std::move(changed));
    }
}

void IconEditor::setFill(const QString &kind, const QColor &color)
{
    QJsonObject changed{icon()};
    icons::setFill(changed, kind, color);
    push(std::move(changed));
}

void IconEditor::undo()
{
    if (!canUndo()) {
        return;
    }
    --m_at;
    emit iconChanged();
    scheduleRender();
}

void IconEditor::redo()
{
    if (!canRedo()) {
        return;
    }
    ++m_at;
    emit iconChanged();
    scheduleRender();
}

void IconEditor::revert()
{
    if (m_saved < 0 || m_saved >= m_history.size()) {
        return;
    }
    push(m_history.at(m_saved));
}

void IconEditor::save()
{
    if (m_status != Status::Ready || m_saving) {
        emit saved(m_status == Status::Ready ? QString{} : tr("The icon is not read yet."));
        return;
    }
    m_saving = true;
    emit savingChanged();
    const qsizetype at{m_at};
    const quint64 generation{m_generation};
    kode::sdk::Files::write(
        child(m_url, QStringLiteral("icon.json")), icons::written(icon()), this,
        [this, at, generation](std::expected<void, QString> done) {
            m_saving = false;
            emit savingChanged();
            if (done && generation == m_generation) {
                m_saved = at;
                emit iconChanged();
            }
            emit saved(done ? QString{} : done.error());
        }
    );
}

QUrl IconEditor::assetUrl(const QString &image) const
{
    return child(child(m_url, QStringLiteral("Assets")), image);
}

void IconEditor::reloadAssets()
{
    if (m_status != Status::Ready) {
        return;
    }
    m_status = Status::Loading;
    emit statusChanged();
    m_assets.clear();
    readAssets(++m_generation);
}

void IconEditor::exportPng(const QUrl &file, const QString &rendition, qint32 size)
{
    if (m_status != Status::Ready) {
        return;
    }
    const QString output{QDir{m_copy->path()}.filePath(QStringLiteral("export-%1.png").arg(rendition))};
    QFile::remove(output);
    const auto write{[this, file, output]() {
        QFile rendered{output};
        if (!rendered.open(QIODevice::ReadOnly)) {
            emit exported(tr("The icon could not be rendered."));
            return;
        }
        kode::sdk::Files::write(file, rendered.readAll(), this, [this](std::expected<void, QString> done) {
            emit exported(done ? QString{} : done.error());
        });
    }};
    const QString tool{icons::ictool()};
    if (tool.isEmpty()) {
        const icons::Shape shape{m_platform == QLatin1String("watchOS") ? icons::Shape::Circle : icons::Shape::Square};
        icons::composed(icon(), m_assets, size, shape).save(output);
        write();
        return;
    }
    auto *const process{std::make_unique<QProcess>(this).release()};
    connect(process, &QProcess::finished, this, [process, write]() {
        process->deleteLater();
        write();
    });
    process->start(
        tool,
        {copyPath(), QStringLiteral("--export-image"), QStringLiteral("--output-file"), output,
         QStringLiteral("--platform"), m_platform, QStringLiteral("--rendition"), rendition, QStringLiteral("--width"),
         QString::number(size), QStringLiteral("--height"), QString::number(size), QStringLiteral("--scale"),
         QStringLiteral("1")}
    );
}
