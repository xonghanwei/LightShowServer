#ifndef LS_REGISTRY_H
#define LS_REGISTRY_H

#include "Interfaces.h"

#include <QColor>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace ls {

template <class T>
class ComponentRegistry {
public:
    using Factory = std::function<std::unique_ptr<T>()>;

    void registerComponent(const QString &typeId, Factory factory)
    {
        if (typeId.isEmpty() || !factory)
            return;
        m_factories.insert(typeId, std::move(factory));
    }

    std::unique_ptr<T> create(const QString &typeId) const
    {
        auto it = m_factories.constFind(typeId);
        if (it == m_factories.constEnd())
            return nullptr;
        return it.value()();
    }

    QStringList typeIds() const { return m_factories.keys(); }
    bool contains(const QString &typeId) const { return m_factories.contains(typeId); }

private:
    QHash<QString, Factory> m_factories;
};

/** 队列/事件类型的描述：工厂 + 兼容性集合 + 属性页 schema。 */
struct ShowTypeDescriptor {
    QString id;
    QString name;
    QColor color;
    std::function<std::unique_ptr<IQueue>()> queueFactory;
    std::function<std::unique_ptr<IEvent>()> eventFactory;
    QSet<QString> allowedEventTypes;
    QJsonObject propertySchema;
    QString pluginId;               // 非空表示来自插件；卸载插件时恢复内置 descriptor
    QString category;               // 事件分类：UI 按此分组（每个分类一个页签），空表示未分类
    UiVisualSpec queueUi;
    UiVisualSpec eventUi;
    EventPayload defaultPayload;    // 默认触发内容：插件按协议预置（方法 + 参数）
    bool valid() const { return !id.isEmpty() && queueFactory && eventFactory; }
};

/** 全局类型注册表：新增队列/事件类型只需注册 descriptor，无需修改核心代码。 */
class ShowTypeRegistry {
public:
    static ShowTypeRegistry &instance();

    void registerType(const ShowTypeDescriptor &descriptor);

    /** 注销插件类型；若该类型原本是内置类型则恢复内置工厂与 UI 默认值。 */
    void unregisterType(const QString &typeId);

    bool isCompatible(const QString &queueTypeId, const QString &eventTypeId) const;
    std::unique_ptr<IQueue> createQueue(const QString &typeId) const;
    std::unique_ptr<IEvent> createEvent(const QString &typeId) const;
    QStringList typeIds() const;
    ShowTypeDescriptor descriptor(const QString &typeId) const;
    QString displayName(const QString &typeId) const;
    QColor color(const QString &typeId) const;

    /** 注册 9 种内置类型；重复调用安全。 */
    void registerBuiltins();

private:
    ShowTypeRegistry() { registerBuiltins(); }
    QHash<QString, ShowTypeDescriptor> m_types;
    QHash<QString, ShowTypeDescriptor> m_builtins;
};

} // namespace ls

#endif // LS_REGISTRY_H
