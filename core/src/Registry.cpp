#include "lightshow/Registry.h"

#include "lightshow/EventMethod.h"

#include "lightshow/Event.h"
#include "lightshow/Queue.h"

#include <QJsonArray>

namespace ls {

ShowTypeRegistry &ShowTypeRegistry::instance()
{
    static ShowTypeRegistry self;
    return self;
}

void ShowTypeRegistry::registerType(const ShowTypeDescriptor &descriptor)
{
    if (!descriptor.valid())
        return;
    m_types.insert(descriptor.id, descriptor);
}

void ShowTypeRegistry::unregisterType(const QString &typeId)
{
    auto builtin = m_builtins.constFind(typeId);
    if (builtin != m_builtins.constEnd()) {
        m_types.insert(typeId, builtin.value());
        return;
    }
    m_types.remove(typeId);
}

bool ShowTypeRegistry::isCompatible(const QString &queueTypeId, const QString &eventTypeId) const
{
    if (queueTypeId.isEmpty() || eventTypeId.isEmpty())
        return false;
    if (queueTypeId == eventTypeId)
        return true;
    // 自定义队列接受所有事件类型：自定义的语义就是“这条轨道什么都能放”，
    // 插件提供的音视频卡片也能直接拖进去。
    if (queueTypeId == showTypeIdToString(ShowTypeId::Custom))
        return true;
    auto it = m_types.constFind(queueTypeId);
    if (it == m_types.constEnd())
        return false;
    return it.value().allowedEventTypes.contains(eventTypeId);
}

std::unique_ptr<IQueue> ShowTypeRegistry::createQueue(const QString &typeId) const
{
    auto it = m_types.constFind(typeId);
    if (it == m_types.constEnd() || !it.value().queueFactory)
        return nullptr;
    return it.value().queueFactory();
}

std::unique_ptr<IEvent> ShowTypeRegistry::createEvent(const QString &typeId) const
{
    auto it = m_types.constFind(typeId);
    if (it == m_types.constEnd() || !it.value().eventFactory)
        return nullptr;
    auto event = it.value().eventFactory();
    if (!event)
        return nullptr;

    // 事件对象里的默认值：方法、槽位、参数、目标点位都不留空，
    // 属性页打开即可用；插件预置的默认 payload 优先，缺的按方法定义补。
    const ShowTypeDescriptor &descriptor = it.value();
    EventPayload payload = event->payload();
    // 统一协议：程序配置决定所有事件用哪种协议，事件自己不再各选各的。
    const QString protocolMethod = EventMethodRegistry::instance().eventProtocol();
    if (EventMethodRegistry::instance().find(typeId, protocolMethod).isValid())
        payload.method = protocolMethod;
    else if (payload.method.isEmpty())
        payload.method = descriptor.defaultPayload.method;
    if (payload.methodSlot == 0 && !payload.method.isEmpty()) {
        payload.methodSlot = EventMethodRegistry::instance().slotOf(typeId, payload.method);
    }
    if (payload.method.isEmpty()) {
        // 没有预置方法：取方法表里第一个实际方法（不含预留槽）。
        const EventMethodRegistry &registry = EventMethodRegistry::instance();
        for (const QString &method : registry.methods(typeId)) {
            const int slot = registry.slotOf(typeId, method);
            if (registry.isReservedSlot(typeId, slot))
                continue;
            payload.method = method;
            payload.methodSlot = slot;
            break;
        }
    }
    // 插件预置的参数优先（按卡片定制），缺的再按方法定义的默认值补。
    for (auto param = descriptor.defaultPayload.params.constBegin();
         param != descriptor.defaultPayload.params.constEnd(); ++param) {
        if (!payload.params.contains(param.key()))
            payload.params.insert(param.key(), param.value());
    }
    if (!payload.method.isEmpty()) {
        const EventMethodSpec spec = EventMethodRegistry::instance().find(typeId, payload.method);
        for (auto param = spec.params.cbegin(); param != spec.params.cend(); ++param) {
            if (payload.params.contains(param.key()))
                continue;
            const QVariantMap def = param.value().toMap();
            if (def.contains(QStringLiteral("default")))
                payload.params.insert(param.key(), def.value(QStringLiteral("default")));
        }
        // 目标点位：取方法绑定的第一个点位。
        if (payload.targetPoint.isEmpty() && !spec.bindings.isEmpty())
            payload.targetPoint = spec.bindings.first().pointName;
    }
    if (payload.targetPoint.isEmpty())
        payload.targetPoint = descriptor.defaultPayload.targetPoint;
    if (!payload.value.isValid())
        payload.value = descriptor.defaultPayload.value;
    event->setPayload(payload);
    return event;
}

QStringList ShowTypeRegistry::typeIds() const
{
    return m_types.keys();
}

ShowTypeDescriptor ShowTypeRegistry::descriptor(const QString &typeId) const
{
    auto it = m_types.constFind(typeId);
    return it == m_types.constEnd() ? ShowTypeDescriptor() : it.value();
}

QString ShowTypeRegistry::displayName(const QString &typeId) const
{
    const ShowTypeDescriptor d = descriptor(typeId);
    return d.valid() ? d.name : typeId;
}

QColor ShowTypeRegistry::color(const QString &typeId) const
{
    const ShowTypeDescriptor d = descriptor(typeId);
    return d.valid() ? d.color : QColor("#9E9E9E");
}

namespace {

template <class QueueT, class EventT>
ShowTypeDescriptor makeDescriptor(ShowTypeId id)
{
    ShowTypeDescriptor d;
    d.id = showTypeIdToString(id);
    d.name = showTypeDisplayName(id);
    d.category = showTypeCategory(id);
    d.color = defaultColorFor(id);
    d.queueFactory = []() -> std::unique_ptr<IQueue> { return std::make_unique<QueueT>(); };
    d.eventFactory = []() -> std::unique_ptr<IEvent> { return std::make_unique<EventT>(); };
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), d.id);
    // 事件属性 schema 只放事件自身的属性：UI 接口属性（背景色、边框、字号等）
    // 不进属性页，由各元素的可视属性单独维护。
    QStringList fields = { QStringLiteral("name"), QStringLiteral("color"),
                           QStringLiteral("timeMs"), QStringLiteral("targetPoint"),
                           QStringLiteral("action"), QStringLiteral("value") };
    schema.insert(QStringLiteral("fields"), QJsonArray::fromStringList(fields));
    d.propertySchema = schema;
    d.queueUi = defaultQueueUi(d.id);
    d.eventUi = defaultEventUi(d.id);
    return d;
}

} // namespace

void ShowTypeRegistry::registerBuiltins()
{
    auto add = [this](const ShowTypeDescriptor &d) {
        if (!m_builtins.contains(d.id))
            m_builtins.insert(d.id, d);
        if (!m_types.contains(d.id))
            registerType(d);
    };

    add(makeDescriptor<AudioVideoQueue, AudioVideoEvent>(ShowTypeId::AudioVideo));
    add(makeDescriptor<PowerQueue, PowerEvent>(ShowTypeId::Power));
    add(makeDescriptor<LightQueue, LightEvent>(ShowTypeId::Light));
    add(makeDescriptor<SoundQueue, SoundEvent>(ShowTypeId::Sound));
    add(makeDescriptor<LaserQueue, LaserEvent>(ShowTypeId::Laser));
    add(makeDescriptor<MechanicalQueue, MechanicalEvent>(ShowTypeId::Mechanical));
    add(makeDescriptor<WaterQueue, WaterEvent>(ShowTypeId::Water));
    add(makeDescriptor<LedScreenQueue, LedScreenEvent>(ShowTypeId::LedScreen));
    add(makeDescriptor<CustomQueue, CustomEvent>(ShowTypeId::Custom));

    // 示例扩展：LED 屏队列允许电源事件（开关屏）；可通过 descriptor 机制继续扩展。
    ShowTypeDescriptor led = descriptor(showTypeIdToString(ShowTypeId::LedScreen));
    led.allowedEventTypes.insert(showTypeIdToString(ShowTypeId::Power));
    m_builtins.insert(led.id, led);
    registerType(led);
}

} // namespace ls
