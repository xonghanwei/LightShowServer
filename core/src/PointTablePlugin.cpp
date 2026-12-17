#include "lightshow/PointTablePlugin.h"

#include "lightshow/Gateway.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace ls {

PointTablePluginManager::PointTablePluginManager()
{
    addSearchPath(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins"));
    addSearchPath(QDir::currentPath() + QStringLiteral("/plugins"));
}

PointTablePluginManager &PointTablePluginManager::instance()
{
    static PointTablePluginManager manager;
    return manager;
}

void PointTablePluginManager::addSearchPath(const QString &path)
{
    const QString normalized = QDir::cleanPath(path);
    if (!normalized.isEmpty() && !m_searchPaths.contains(normalized))
        m_searchPaths.append(normalized);
}

QString PointTablePluginManager::resolvePath(const QString &idOrPath) const
{
    if (idOrPath.trimmed().isEmpty())
        return QString();

    QStringList bases;
    const QFileInfo direct(idOrPath);
    if (direct.isAbsolute() || idOrPath.contains(QLatin1Char('/')) || idOrPath.contains(QLatin1Char('\\'))) {
        bases << idOrPath;
    } else {
        for (const QString &path : m_searchPaths)
            bases << path + QStringLiteral("/") + idOrPath;
    }

    const QStringList suffixes = { QString(), QStringLiteral(".dll"), QStringLiteral(".so"),
                                   QStringLiteral(".dylib") };
    for (const QString &base : bases) {
        for (const QString &suffix : suffixes) {
            QFileInfo candidate(base + suffix);
            if (candidate.isFile())
                return candidate.canonicalFilePath();
        }
        // MinGW MODULE 产物名为 lib<target>.dll，target 常用下划线而插件 id 用连字符。
        const QFileInfo baseInfo(base);
        QStringList names = { baseInfo.fileName(),
                              QString(baseInfo.fileName()).replace(QLatin1Char('-'), QLatin1Char('_')),
                              QString(baseInfo.fileName()).replace(QLatin1Char('_'), QLatin1Char('-')),
                              QStringLiteral("ls_points_")
                                  + QString(baseInfo.fileName()).replace(QLatin1Char('-'), QLatin1Char('_')) };
        names.removeDuplicates();
        for (const QString &name : names) {
            for (const QString &extension : { QStringLiteral(".dll"), QStringLiteral(".so"),
                                              QStringLiteral(".dylib") }) {
                QFileInfo candidate(baseInfo.absolutePath() + QStringLiteral("/lib") + name + extension);
                if (candidate.isFile())
                    return candidate.canonicalFilePath();
            }
        }
    }
    return QString();
}

bool PointTablePluginManager::loadFile(const QString &path, QString *error)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.isFile()) {
        if (error) *error = QStringLiteral("点表插件文件不存在: ") + path;
        return false;
    }
    const QString canonical = fileInfo.canonicalFilePath();
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->second->info.path == canonical) {
            if (error) *error = QStringLiteral("点表插件已加载: ") + canonical;
            return false;
        }
    }

    auto loader = std::make_unique<QPluginLoader>(canonical);
    if (!loader->load()) {
        if (error) *error = loader->errorString();
        return false;
    }
    QObject *instance = loader->instance();
    auto *plugin = qobject_cast<IPointTablePlugin *>(instance);
    if (!plugin) {
        if (error) *error = QStringLiteral("不是有效的点表插件: ") + canonical;
        loader->unload();
        return false;
    }

    const QString id = plugin->id().trimmed();
    if (id.isEmpty()) {
        if (error) *error = QStringLiteral("点表插件缺少 id: ") + canonical;
        loader->unload();
        return false;
    }
    if (m_entries.find(id) != m_entries.end()) {
        if (error) *error = QStringLiteral("点表插件 id 重复: ") + id;
        loader->unload();
        return false;
    }

    auto entry = std::make_unique<Entry>();
    entry->loader = std::move(loader);
    entry->plugin = plugin;
    entry->info.id = id;
    entry->info.name = plugin->name();
    entry->info.version = plugin->version();
    entry->info.description = plugin->description();
    entry->info.path = canonical;
    entry->info.fileName = fileInfo.fileName();
    entry->info.supportedEventTypes = plugin->supportedEventTypes();
    m_entries.emplace(id, std::move(entry));
    return true;
}

int PointTablePluginManager::loadFiles(const QStringList &paths, QStringList *errors)
{
    int loaded = 0;
    for (const QString &path : paths) {
        QString error;
        if (loadFile(path, &error))
            ++loaded;
        else if (errors)
            errors->append(error);
    }
    return loaded;
}

int PointTablePluginManager::loadDirectory(const QString &directory, QString *error)
{
    const QDir dir(directory);
    if (!dir.exists()) {
        if (error) *error = QStringLiteral("点表插件目录不存在: ") + directory;
        return 0;
    }
    addSearchPath(dir.absolutePath());
    const QStringList files = dir.entryList({ QStringLiteral("*.dll"), QStringLiteral("*.so"),
                                              QStringLiteral("*.dylib") },
                                            QDir::Files, QDir::Name);
    int loaded = 0;
    for (const QString &fileName : files) {
        QString pluginError;
        if (loadFile(dir.absoluteFilePath(fileName), &pluginError))
            ++loaded;
    }
    return loaded;
}

bool PointTablePluginManager::loadById(const QString &idOrPath, QString *error)
{
    if (plugin(idOrPath))
        return true;
    const QString path = resolvePath(idOrPath);
    if (path.isEmpty()) {
        if (error) *error = QStringLiteral("找不到点表插件: ") + idOrPath;
        return false;
    }
    return loadFile(path, error);
}

QStringList PointTablePluginManager::pluginIds() const
{
    QStringList ids;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        ids << it->first;
    return ids;
}

PointTablePluginInfo PointTablePluginManager::info(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? PointTablePluginInfo() : it->second->info;
}

IPointTablePlugin *PointTablePluginManager::plugin(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : it->second->plugin;
}

ControlPointTable PointTablePluginManager::mergedTable(const QStringList &pluginIds,
                                                       bool *ok, QString *error) const
{
    ControlPointTable table;
    table.enabled = !pluginIds.isEmpty();
    bool success = true;
    for (const QString &id : pluginIds) {
        IPointTablePlugin *candidate = plugin(id);
        if (!candidate) {
            success = false;
            if (error)
                error->append(QStringLiteral("点表插件未加载: ") + id + QStringLiteral("\n"));
            continue;
        }
        mergeControlPointTable(&table, candidate->pointTable(), true);
    }
    if (ok) *ok = success;
    return table;
}

bool PointTablePluginManager::unload(const QString &id)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end())
        return false;
    it->second->loader->unload();
    m_entries.erase(it);
    return true;
}

void PointTablePluginManager::clear()
{
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
        it->second->loader->unload();
    m_entries.clear();
}

} // namespace ls
