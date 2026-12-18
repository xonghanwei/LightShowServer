#ifndef LS_COMPONENTPLUGIN_H
#define LS_COMPONENTPLUGIN_H

#include "Interfaces.h"
#include "EventMethod.h"
#include "UiModel.h"

#include <QObject>
#include <QPluginLoader>
#include <QHash>
#include <QStringList>

#include <map>
#include <memory>

#define LS_EVENTPLUGIN_IID "com.lightshow.LightShowServer.EventPlugin/1.0"
#define LS_QUEUEPLUGIN_IID "com.lightshow.LightShowServer.QueuePlugin/1.0"

namespace ls {

/**
 * 事件插件：以动态库形式提供一个或多个事件类型。
 * 插件同时给出默认 UI 属性，后期 UI 可直接按 UiVisualSpec 绘制或据此创建事件。
 */
class IEventPlugin {
public:
    virtual ~IEventPlugin() = default;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual QString version() const = 0;
    virtual QString description() const = 0;

    virtual QStringList eventTypeIds() const = 0;
    /**
     * 事件类型的默认 UI 属性。
     * 其中的 id 字段是**卡片 id**：插件按自己的 guid 规范配置（全局唯一），
     * 事件实例 id 由它派生（卡片 id + 序号），外部按卡片 id 引用不会与实例 id 混淆。
     */
    virtual UiVisualSpec defaultEventUi(const QString &typeId) const = 0;

    /** 事件分类标签：UI 按此把事件卡片分页；返回空时按插件名归类。 */
    virtual QString category(const QString &typeId) const { Q_UNUSED(typeId); return QString(); }

    /**
     * 该事件类型可放入的队列类型 id。
     * 插件声明后，加载时会把事件类型补进对应队列的可接受事件集合
     * （内置队列的类型 id 不必写死在插件里）。
     */
    virtual QStringList compatibleQueueTypes(const QString &eventTypeId) const
    {
        Q_UNUSED(eventTypeId);
        return {};
    }

    /**
     * 该事件类型的方法定义（方法 + 参数 + 点位绑定）。
     * 由**宿主**注册进方法表：插件与宿主各自静态链接 core，
     * 插件直接写自己的方法表单例会与宿主不一致。
     */
    virtual QList<ls::EventMethodSpec> eventMethods(const QString &typeId) const
    {
        Q_UNUSED(typeId);
        return {};
    }

    /**
     * 该事件类型的默认触发内容（方法 + 参数）。
     * 插件可按设备协议预置（如 Modbus TCP 的从机地址、功能码、起始地址等）。
     */
    virtual ls::EventPayload defaultEventPayload(const QString &typeId) const
    {
        Q_UNUSED(typeId);
        return ls::EventPayload();
    }
};

/** 队列插件：提供一个或多个队列类型、兼容事件集合及默认 UI 属性。 */
class IQueuePlugin {
public:
    virtual ~IQueuePlugin() = default;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual QString version() const = 0;
    virtual QString description() const = 0;

    virtual QStringList queueTypeIds() const = 0;
    virtual QStringList allowedEventTypes(const QString &queueTypeId) const = 0;
    virtual UiVisualSpec defaultQueueUi(const QString &queueTypeId) const = 0;

    /** 分类标签：UI 按此把该队列类型的事件卡片分页；返回空时按插件名归类。 */
    virtual QString category(const QString &typeId) const { Q_UNUSED(typeId); return QString(); }
};

struct ComponentPluginInfo {
    QString id;
    QString name;
    QString version;
    QString description;
    QString path;
    QString fileName;
    QStringList typeIds;
};

/** 事件插件加载器：支持文件、id、目录扫描；加载后类型自动进入 ShowTypeRegistry。 */
class EventPluginManager {
public:
    static EventPluginManager &instance();

    void addSearchPath(const QString &path);
    QStringList searchPaths() const { return m_searchPaths; }

    bool loadFile(const QString &path, QString *error = nullptr);
    int loadFiles(const QStringList &paths, QStringList *errors = nullptr);
    int loadDirectory(const QString &directory, QString *error = nullptr);
    bool loadById(const QString &idOrPath, QString *error = nullptr);

    QStringList pluginIds() const;
    QStringList typeIds() const;
    ComponentPluginInfo info(const QString &id) const;
    IEventPlugin *plugin(const QString &id) const;

    /** 绕过注册表直接按 UI 描述创建事件；调用方拥有所有权。 */
    std::unique_ptr<IEvent> createEvent(const QString &typeId, const UiVisualSpec &ui = UiVisualSpec(),
                                        QString *error = nullptr) const;

    bool unload(const QString &id);
    void clear();

private:
    EventPluginManager();

    struct Entry {
        std::unique_ptr<QPluginLoader> loader;
        IEventPlugin *plugin = nullptr;      // 由 loader 持有
        ComponentPluginInfo info;
        QStringList registeredTypeIds;
        /** 事件类型 → 被补充了兼容关系的队列类型 id（卸载时撤销）。 */
        QHash<QString, QStringList> queueCompatibility;
    };

    QString resolvePath(const QString &idOrPath) const;

    std::map<QString, std::unique_ptr<Entry>> m_entries;
    QStringList m_searchPaths;
};

/** 队列插件加载器：与事件插件共用注册表，但由不同 IID 区分。 */
class QueuePluginManager {
public:
    static QueuePluginManager &instance();

    void addSearchPath(const QString &path);
    QStringList searchPaths() const { return m_searchPaths; }

    bool loadFile(const QString &path, QString *error = nullptr);
    int loadFiles(const QStringList &paths, QStringList *errors = nullptr);
    int loadDirectory(const QString &directory, QString *error = nullptr);
    bool loadById(const QString &idOrPath, QString *error = nullptr);

    QStringList pluginIds() const;
    QStringList typeIds() const;
    ComponentPluginInfo info(const QString &id) const;
    IQueuePlugin *plugin(const QString &id) const;

    std::unique_ptr<IQueue> createQueue(const QString &typeId, const UiVisualSpec &ui = UiVisualSpec(),
                                        QString *error = nullptr) const;

    bool unload(const QString &id);
    void clear();

private:
    QueuePluginManager();

    struct Entry {
        std::unique_ptr<QPluginLoader> loader;
        IQueuePlugin *plugin = nullptr;
        ComponentPluginInfo info;
        QStringList registeredTypeIds;
    };

    QString resolvePath(const QString &idOrPath) const;

    std::map<QString, std::unique_ptr<Entry>> m_entries;
    QStringList m_searchPaths;
};

} // namespace ls

Q_DECLARE_INTERFACE(ls::IEventPlugin, LS_EVENTPLUGIN_IID)
Q_DECLARE_INTERFACE(ls::IQueuePlugin, LS_QUEUEPLUGIN_IID)

#endif // LS_COMPONENTPLUGIN_H
