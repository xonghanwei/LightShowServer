#ifndef LS_POINTTABLEPLUGIN_H
#define LS_POINTTABLEPLUGIN_H

#include "Gateway.h"

#include <QObject>
#include <QPluginLoader>
#include <QStringList>

#include <map>
#include <memory>

#define LS_POINTTABLEPLUGIN_IID "com.lightshow.LightShowServer.PointTablePlugin/1.0"

namespace ls {

/**
 * Modbus 点表插件接口。
 * 插件以独立动态库存在，返回完整 ControlPointTable；不同插件可同时加载并按顺序覆盖。
 */
class IPointTablePlugin {
public:
    virtual ~IPointTablePlugin() = default;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual QString version() const = 0;
    virtual QString description() const = 0;
    virtual QStringList supportedEventTypes() const = 0;
    virtual ControlPointTable pointTable() const = 0;
};

struct PointTablePluginInfo {
    QString id;
    QString name;
    QString version;
    QString description;
    QString path;
    QString fileName;
    QStringList supportedEventTypes;
};

/** 点表插件加载器：支持文件路径、插件 id、目录扫描与多插件点表合并。 */
class PointTablePluginManager {
public:
    static PointTablePluginManager &instance();

    void addSearchPath(const QString &path);
    QStringList searchPaths() const { return m_searchPaths; }

    bool loadFile(const QString &path, QString *error = nullptr);
    int loadFiles(const QStringList &paths, QStringList *errors = nullptr);
    int loadDirectory(const QString &directory, QString *error = nullptr);
    bool loadById(const QString &idOrPath, QString *error = nullptr);

    QStringList pluginIds() const;
    PointTablePluginInfo info(const QString &id) const;
    IPointTablePlugin *plugin(const QString &id) const;

    /** 按给定顺序合并插件点表；后加载/后列出的插件覆盖同名点位。 */
    ControlPointTable mergedTable(const QStringList &pluginIds, bool *ok = nullptr,
                                  QString *error = nullptr) const;

    bool unload(const QString &id);
    void clear();

private:
    PointTablePluginManager();

    struct Entry {
        std::unique_ptr<QPluginLoader> loader;
        IPointTablePlugin *plugin = nullptr;   // 由 loader 持有
        PointTablePluginInfo info;
    };

    QString resolvePath(const QString &idOrPath) const;

    std::map<QString, std::unique_ptr<Entry>> m_entries;
    QStringList m_searchPaths;
};

} // namespace ls

Q_DECLARE_INTERFACE(ls::IPointTablePlugin, LS_POINTTABLEPLUGIN_IID)

#endif // LS_POINTTABLEPLUGIN_H
