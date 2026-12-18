#include "lightshow/ComponentPlugin.h"

#include "lightshow/Event.h"
#include "lightshow/Queue.h"
#include "lightshow/Registry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

namespace ls {
namespace {

QString resolvePluginPath(const QString &idOrPath, const QStringList &searchPaths,
                          const QString &targetPrefix)
{
    if (idOrPath.trimmed().isEmpty())
        return QString();

    QStringList bases;
    const QFileInfo direct(idOrPath);
    if (direct.isAbsolute() || idOrPath.contains(QLatin1Char('/'))
        || idOrPath.contains(QLatin1Char('\\'))) {
        bases << idOrPath;
    } else {
        for (const QString &path : searchPaths)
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
                              targetPrefix + QString(baseInfo.fileName()).replace(QLatin1Char('-'), QLatin1Char('_')) };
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

void addPluginSearchPath(QStringList *paths, const QString &path)
{
    const QString normalized = QDir::cleanPath(path);
    if (!normalized.isEmpty() && !paths->contains(normalized))
        paths->append(normalized);
}

QStringList pluginFiles(const QString &directory)
{
    const QDir dir(directory);
    if (!dir.exists())
        return QStringList();
    return dir.entryList({ QStringLiteral("*.dll"), QStringLiteral("*.so"),
                           QStringLiteral("*.dylib") }, QDir::Files, QDir::Name);
}

bool isEmptyUi(const UiVisualSpec &ui)
{
    return ui.elementType.isEmpty() && ui.typeId.isEmpty() && ui.id.isEmpty()
        && ui.name.isEmpty();
}

QJsonObject componentPropertySchema(const QString &typeId)
{
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), typeId);
    // 与内置类型一致：schema 只放事件自身的属性，不含 UI 接口属性。
    QStringList fields = { QStringLiteral("name"), QStringLiteral("color"),
                           QStringLiteral("timeMs"), QStringLiteral("targetPoint"),
                           QStringLiteral("action"), QStringLiteral("value") };
    schema.insert(QStringLiteral("fields"), QJsonArray::fromStringList(fields));
    return schema;
}

/** 若类型已由另一个插件注册则拒绝，避免两个插件静默互相覆盖。 */
QString conflictingPluginId(const QStringList &typeIds, const QString &ownPluginId)
{
    ShowTypeRegistry &registry = ShowTypeRegistry::instance();
    for (const QString &typeId : typeIds) {
        const QString owner = registry.descriptor(typeId).pluginId;
        if (!owner.isEmpty() && owner != ownPluginId)
            return typeId;
    }
    return QString();
}

} // namespace

EventPluginManager::EventPluginManager()
{
    addSearchPath(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins"));
    addSearchPath(QDir::currentPath() + QStringLiteral("/plugins"));
}

EventPluginManager &EventPluginManager::instance()
{
    static EventPluginManager manager;
    return manager;
}

void EventPluginManager::addSearchPath(const QString &path)
{
    addPluginSearchPath(&m_searchPaths, path);
}

QString EventPluginManager::resolvePath(const QString &idOrPath) const
{
    return resolvePluginPath(idOrPath, m_searchPaths, QStringLiteral("ls_events_"));
}

bool EventPluginManager::loadFile(const QString &path, QString *error)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.isFile()) {
        if (error) *error = QStringLiteral("事件插件文件不存在: ") + path;
        return false;
    }
    const QString canonical = fileInfo.canonicalFilePath();
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->second->info.path == canonical) {
            if (error) *error = QStringLiteral("事件插件已加载: ") + canonical;
            return false;
        }
    }

    auto loader = std::make_unique<QPluginLoader>(canonical);
    if (!loader->load()) {
        if (error) *error = loader->errorString();
        return false;
    }
    auto *plugin = qobject_cast<IEventPlugin *>(loader->instance());
    if (!plugin) {
        if (error) *error = QStringLiteral("不是有效的事件插件: ") + canonical;
        loader->unload();
        return false;
    }

    const QString id = plugin->id().trimmed();
    if (id.isEmpty()) {
        if (error) *error = QStringLiteral("事件插件缺少 id: ") + canonical;
        loader->unload();
        return false;
    }
    if (m_entries.find(id) != m_entries.end()) {
        if (error) *error = QStringLiteral("事件插件 id 重复: ") + id;
        loader->unload();
        return false;
    }
    const QStringList typeIds = plugin->eventTypeIds();
    if (typeIds.isEmpty()) {
        if (error) *error = QStringLiteral("事件插件未声明事件类型: ") + id;
        loader->unload();
        return false;
    }
    const QString conflict = conflictingPluginId(typeIds, id);
    if (!conflict.isEmpty()) {
        if (error) *error = QStringLiteral("事件类型已被其他插件注册: ") + conflict;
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
    entry->info.typeIds = typeIds;

    ShowTypeRegistry &registry = ShowTypeRegistry::instance();
    for (const QString &typeId : typeIds) {
        const UiVisualSpec ui = plugin->defaultEventUi(typeId);
        ShowTypeDescriptor descriptor;
        descriptor.id = typeId;
        descriptor.name = ui.name.isEmpty() ? plugin->name() : ui.name;
        descriptor.color = ui.color;
        descriptor.pluginId = id;
        descriptor.category = plugin->category(typeId).isEmpty() ? plugin->name()
                                                                  : plugin->category(typeId);
        descriptor.queueUi = defaultQueueUi(typeId);
        descriptor.eventUi = ui;
        descriptor.eventUi.elementType = QStringLiteral("event");
        descriptor.eventUi.typeId = typeId;
        descriptor.queueUi.elementType = QStringLiteral("queue");
        descriptor.queueUi.typeId = typeId;
        descriptor.propertySchema = componentPropertySchema(typeId);
        // 插件按协议预置的默认触发内容（方法 + 参数）。
        descriptor.defaultPayload = plugin->defaultEventPayload(typeId);
        // 对象由宿主 core 创建：插件 DLL 与宿主各自静态链接 core，若插件内实例化，
        // 其方法会引用插件自己的注册表副本，导致兼容性与单例状态不一致。
        descriptor.eventFactory = [typeId, ui]() -> std::unique_ptr<IEvent> {
            auto event = std::make_unique<EventBase>(typeId);
            event->setUiSpec(ui);
            return event;
        };
        descriptor.queueFactory = [typeId]() -> std::unique_ptr<IQueue> {
            return std::make_unique<QueueBase>(typeId);
        };
        registry.registerType(descriptor);
        entry->registeredTypeIds.append(typeId);

        // 插件提供的方法：由宿主注册进方法表（插件与宿主各持一份 core 单例，
        // 插件自己注册会写进副本，宿主查不到）。
        const QList<ls::EventMethodSpec> methods = plugin->eventMethods(typeId);
        ls::EventMethodRegistry &methodRegistry = ls::EventMethodRegistry::instance();
        for (const ls::EventMethodSpec &spec : methods)
            methodRegistry.registerMethod(typeId, spec);
        // 通用方法（ArtNet 报文 / 通用十六进制报文）：插件类型同样可用。
        // 必须在补齐预留槽位之前注册，否则没有空槽位可用。
        methodRegistry.registerCommonMethods(typeId);
        methodRegistry.fillSlotsFor(typeId);

        // 插件声明的兼容队列：把该事件类型补进对应队列的可接受事件集合，
        // 插件事件卡片才能直接拖进这些队列（如内置的「音视频播放」）。
        for (const QString &queueTypeId : plugin->compatibleQueueTypes(typeId)) {
            ShowTypeDescriptor queueDescriptor = registry.descriptor(queueTypeId);
            if (!queueDescriptor.valid())
                continue;
            queueDescriptor.allowedEventTypes.insert(typeId);
            registry.registerType(queueDescriptor);
            entry->queueCompatibility[typeId].append(queueTypeId);
        }
    }

    m_entries.emplace(id, std::move(entry));
    return true;
}

int EventPluginManager::loadFiles(const QStringList &paths, QStringList *errors)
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

int EventPluginManager::loadDirectory(const QString &directory, QString *error)
{
    if (!QDir(directory).exists()) {
        if (error) *error = QStringLiteral("事件插件目录不存在: ") + directory;
        return 0;
    }
    addSearchPath(directory);
    int loaded = 0;
    for (const QString &fileName : pluginFiles(directory)) {
        if (loadFile(QDir(directory).absoluteFilePath(fileName)))
            ++loaded;
    }
    return loaded;
}

bool EventPluginManager::loadById(const QString &idOrPath, QString *error)
{
    if (plugin(idOrPath))
        return true;
    const QString path = resolvePath(idOrPath);
    if (path.isEmpty()) {
        if (error) *error = QStringLiteral("找不到事件插件: ") + idOrPath;
        return false;
    }
    return loadFile(path, error);
}

QStringList EventPluginManager::pluginIds() const
{
    QStringList ids;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        ids << it->first;
    return ids;
}

QStringList EventPluginManager::typeIds() const
{
    QStringList ids;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        ids << it->second->info.typeIds;
    return ids;
}

ComponentPluginInfo EventPluginManager::info(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? ComponentPluginInfo() : it->second->info;
}

IEventPlugin *EventPluginManager::plugin(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : it->second->plugin;
}

std::unique_ptr<IEvent> EventPluginManager::createEvent(const QString &typeId,
                                                        const UiVisualSpec &ui,
                                                        QString *error) const
{
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        Entry *entry = it->second.get();
        if (!entry->info.typeIds.contains(typeId))
            continue;
        UiVisualSpec effective = isEmptyUi(ui) ? entry->plugin->defaultEventUi(typeId) : ui;
        effective.elementType = QStringLiteral("event");
        effective.typeId = typeId;
        auto event = std::make_unique<EventBase>(typeId);
        event->setUiSpec(effective);
        return event;
    }
    if (error) *error = QStringLiteral("事件类型未由插件注册: ") + typeId;
    return nullptr;
}

bool EventPluginManager::unload(const QString &id)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end())
        return false;
    ShowTypeRegistry &registry = ShowTypeRegistry::instance();
    // 先撤销对队列的兼容补充：队列不保留已卸载插件的事件类型。
    const QHash<QString, QStringList> compatibility = it->second->queueCompatibility;
    for (auto compat = compatibility.cbegin(); compat != compatibility.cend(); ++compat) {
        for (const QString &queueTypeId : compat.value()) {
            ShowTypeDescriptor queueDescriptor = registry.descriptor(queueTypeId);
            if (!queueDescriptor.valid())
                continue;
            queueDescriptor.allowedEventTypes.remove(compat.key());
            registry.registerType(queueDescriptor);
        }
    }
    const QStringList registered = it->second->registeredTypeIds;
    for (auto typeIt = registered.crbegin(); typeIt != registered.crend(); ++typeIt)
        registry.unregisterType(*typeIt);
    it->second->loader->unload();
    m_entries.erase(it);
    return true;
}

void EventPluginManager::clear()
{
    const QStringList ids = pluginIds();
    for (const QString &id : ids)
        unload(id);
}

QueuePluginManager::QueuePluginManager()
{
    addSearchPath(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins"));
    addSearchPath(QDir::currentPath() + QStringLiteral("/plugins"));
}

QueuePluginManager &QueuePluginManager::instance()
{
    static QueuePluginManager manager;
    return manager;
}

void QueuePluginManager::addSearchPath(const QString &path)
{
    addPluginSearchPath(&m_searchPaths, path);
}

QString QueuePluginManager::resolvePath(const QString &idOrPath) const
{
    return resolvePluginPath(idOrPath, m_searchPaths, QStringLiteral("ls_queues_"));
}

bool QueuePluginManager::loadFile(const QString &path, QString *error)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.isFile()) {
        if (error) *error = QStringLiteral("队列插件文件不存在: ") + path;
        return false;
    }
    const QString canonical = fileInfo.canonicalFilePath();
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->second->info.path == canonical) {
            if (error) *error = QStringLiteral("队列插件已加载: ") + canonical;
            return false;
        }
    }

    auto loader = std::make_unique<QPluginLoader>(canonical);
    if (!loader->load()) {
        if (error) *error = loader->errorString();
        return false;
    }
    auto *plugin = qobject_cast<IQueuePlugin *>(loader->instance());
    if (!plugin) {
        if (error) *error = QStringLiteral("不是有效的队列插件: ") + canonical;
        loader->unload();
        return false;
    }

    const QString id = plugin->id().trimmed();
    if (id.isEmpty()) {
        if (error) *error = QStringLiteral("队列插件缺少 id: ") + canonical;
        loader->unload();
        return false;
    }
    if (m_entries.find(id) != m_entries.end()) {
        if (error) *error = QStringLiteral("队列插件 id 重复: ") + id;
        loader->unload();
        return false;
    }
    const QStringList typeIds = plugin->queueTypeIds();
    if (typeIds.isEmpty()) {
        if (error) *error = QStringLiteral("队列插件未声明队列类型: ") + id;
        loader->unload();
        return false;
    }
    const QString conflict = conflictingPluginId(typeIds, id);
    if (!conflict.isEmpty()) {
        if (error) *error = QStringLiteral("队列类型已被其他插件注册: ") + conflict;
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
    entry->info.typeIds = typeIds;

    ShowTypeRegistry &registry = ShowTypeRegistry::instance();
    for (const QString &typeId : typeIds) {
        const UiVisualSpec ui = plugin->defaultQueueUi(typeId);
        ShowTypeDescriptor descriptor;
        descriptor.id = typeId;
        descriptor.name = ui.name.isEmpty() ? plugin->name() : ui.name;
        descriptor.color = ui.color;
        descriptor.pluginId = id;
        descriptor.category = plugin->category(typeId).isEmpty() ? plugin->name()
                                                                  : plugin->category(typeId);
        descriptor.queueUi = ui;
        descriptor.queueUi.elementType = QStringLiteral("queue");
        descriptor.queueUi.typeId = typeId;
        descriptor.eventUi = defaultEventUi(typeId);
        descriptor.eventUi.elementType = QStringLiteral("event");
        descriptor.eventUi.typeId = typeId;
        for (const QString &eventType : plugin->allowedEventTypes(typeId))
            descriptor.allowedEventTypes.insert(eventType);
        descriptor.propertySchema = componentPropertySchema(typeId);
        descriptor.queueFactory = [typeId, ui]() -> std::unique_ptr<IQueue> {
            auto queue = std::make_unique<QueueBase>(typeId);
            queue->setUiSpec(ui);
            return queue;
        };
        descriptor.eventFactory = [typeId]() -> std::unique_ptr<IEvent> {
            return std::make_unique<EventBase>(typeId);
        };
        registry.registerType(descriptor);
        entry->registeredTypeIds.append(typeId);
    }

    m_entries.emplace(id, std::move(entry));
    return true;
}

int QueuePluginManager::loadFiles(const QStringList &paths, QStringList *errors)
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

int QueuePluginManager::loadDirectory(const QString &directory, QString *error)
{
    if (!QDir(directory).exists()) {
        if (error) *error = QStringLiteral("队列插件目录不存在: ") + directory;
        return 0;
    }
    addSearchPath(directory);
    int loaded = 0;
    for (const QString &fileName : pluginFiles(directory)) {
        if (loadFile(QDir(directory).absoluteFilePath(fileName)))
            ++loaded;
    }
    return loaded;
}

bool QueuePluginManager::loadById(const QString &idOrPath, QString *error)
{
    if (plugin(idOrPath))
        return true;
    const QString path = resolvePath(idOrPath);
    if (path.isEmpty()) {
        if (error) *error = QStringLiteral("找不到队列插件: ") + idOrPath;
        return false;
    }
    return loadFile(path, error);
}

QStringList QueuePluginManager::pluginIds() const
{
    QStringList ids;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        ids << it->first;
    return ids;
}

QStringList QueuePluginManager::typeIds() const
{
    QStringList ids;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        ids << it->second->info.typeIds;
    return ids;
}

ComponentPluginInfo QueuePluginManager::info(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? ComponentPluginInfo() : it->second->info;
}

IQueuePlugin *QueuePluginManager::plugin(const QString &id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : it->second->plugin;
}

std::unique_ptr<IQueue> QueuePluginManager::createQueue(const QString &typeId,
                                                        const UiVisualSpec &ui,
                                                        QString *error) const
{
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        Entry *entry = it->second.get();
        if (!entry->info.typeIds.contains(typeId))
            continue;
        UiVisualSpec effective = isEmptyUi(ui) ? entry->plugin->defaultQueueUi(typeId) : ui;
        effective.elementType = QStringLiteral("queue");
        effective.typeId = typeId;
        auto queue = std::make_unique<QueueBase>(typeId);
        queue->setUiSpec(effective);
        return queue;
    }
    if (error) *error = QStringLiteral("队列类型未由插件注册: ") + typeId;
    return nullptr;
}

bool QueuePluginManager::unload(const QString &id)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end())
        return false;
    ShowTypeRegistry &registry = ShowTypeRegistry::instance();
    const QStringList registered = it->second->registeredTypeIds;
    for (auto typeIt = registered.crbegin(); typeIt != registered.crend(); ++typeIt)
        registry.unregisterType(*typeIt);
    it->second->loader->unload();
    m_entries.erase(it);
    return true;
}

void QueuePluginManager::clear()
{
    const QStringList ids = pluginIds();
    for (const QString &id : ids)
        unload(id);
}

} // namespace ls
