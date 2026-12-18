#include "lightshow/Event.h"

#include "lightshow/Registry.h"

namespace ls {

EventBase::EventBase(QString typeId, QObject *parent)
    : IEvent(parent)
    , m_typeId(std::move(typeId))
    , m_color(defaultColorFor(showTypeIdFromString(m_typeId)))
    , m_ui(defaultEventUi(m_typeId))
{
    // 事件对象自带默认值：名称取类型显示名，动作与数值给通用默认，
    // 属性页打开时不会是一片空白。
    m_name = ShowTypeRegistry::instance().displayName(m_typeId);
    m_payload.action = PointAction::Write;
    m_payload.value = 0;
    m_payload.attributes = m_attributes;
}

void EventBase::setId(const QString &id)
{
    if (m_id == id)
        return;
    m_id = id;
    m_ui.id = id;
}

void EventBase::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    m_ui.name = name;
    emit uiChanged();
}

void EventBase::setColor(const QColor &color)
{
    if (m_color == color)
        return;
    m_color = color;
    m_ui.color = color;
    emit uiChanged();
}

UiVisualSpec EventBase::uiSnapshot() const
{
    UiVisualSpec result = m_ui;
    result.elementType = QStringLiteral("event");
    result.typeId = m_typeId;
    result.id = m_id;
    result.name = m_name;
    result.color = m_color;
    return result;
}

void EventBase::setUiSpec(const UiVisualSpec &spec)
{
    if (m_ui == spec)
        return;
    m_ui = spec;
    if (!spec.id.isEmpty())
        m_id = spec.id;
    m_name = spec.name;
    m_color = spec.color;
    emit uiChanged();
}

void EventBase::setTriggerTimeMs(qint64 ms)
{
    // 触发时间是相对演出起点的偏移，允许为负（事件早于演出开始时刻）。
    // 是否必须落在表演时间范围内，由项目属性「事件限制在表演时间内」决定。
    if (m_triggerTimeMs == ms)
        return;
    m_triggerTimeMs = ms;
    emit triggerTimeChanged(m_id, m_triggerTimeMs); // 队列据此重新按触发时间排序
}

void EventBase::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit uiChanged();
}

void EventBase::setTriggerable(bool triggerable)
{
    if (m_triggerable == triggerable)
        return;
    m_triggerable = triggerable;
    emit uiChanged();
}

void EventBase::setPayload(const EventPayload &payload)
{
    m_payload = payload;
    m_attributes = payload.attributes;
    if (!m_payload.method.isEmpty())
        m_attributes.insert(QStringLiteral("method"), m_payload.method);
    if (m_payload.methodSlot > 0)
        m_attributes.insert(QStringLiteral("methodSlot"), m_payload.methodSlot);
    if (!m_payload.params.isEmpty())
        m_attributes.insert(QStringLiteral("params"), m_payload.params);
    m_payload.attributes = m_attributes;
}

void EventBase::setAttribute(const QString &key, const QVariant &value)
{
    if (value.isNull())
        m_attributes.remove(key);
    else
        m_attributes.insert(key, value);
    refreshPayload();
}

void EventBase::refreshPayload()
{
    m_payload.attributes = m_attributes;
    m_payload.method = m_attributes.value(QStringLiteral("method")).toString();
    m_payload.methodSlot = m_attributes.value(QStringLiteral("methodSlot")).toInt(0);
    m_payload.params = m_attributes.value(QStringLiteral("params")).toMap();
    if (m_payload.targetPoint.isEmpty())
        m_payload.targetPoint = m_attributes.value(QStringLiteral("targetPoint")).toString();
    if (!m_attributes.contains(QStringLiteral("action")))
        return;
    bool ok = false;
    m_payload.action = pointActionFromString(m_attributes.value(QStringLiteral("action")).toString(), &ok);
    if (!ok)
        m_payload.action = PointAction::Write;
}

QJsonObject EventBase::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), m_id);
    obj.insert(QStringLiteral("name"), m_name);
    obj.insert(QStringLiteral("type"), m_typeId);
    obj.insert(QStringLiteral("color"), colorToString(m_color));
    obj.insert(QStringLiteral("timeMs"), static_cast<qint64>(m_triggerTimeMs));
    obj.insert(QStringLiteral("enabled"), m_enabled);
    obj.insert(QStringLiteral("triggerable"), m_triggerable);
    obj.insert(QStringLiteral("payload"), m_payload.toJson());
    obj.insert(QStringLiteral("ui"), uiSnapshot().toJson());
    return obj;
}

bool EventBase::fromJson(const QJsonObject &obj)
{
    if (obj.isEmpty())
        return false;
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (!type.isEmpty() && type != m_typeId) {
        if (!ShowTypeRegistry::instance().isCompatible(m_typeId, type))
            return false;
    }
    m_id = obj.value(QStringLiteral("id")).toString();
    m_name = obj.value(QStringLiteral("name")).toString();
    m_color = colorFromString(obj.value(QStringLiteral("color")).toString(), m_color);
    setTriggerTimeMs(obj.value(QStringLiteral("timeMs")).toVariant().toLongLong());
    // 兼容旧版字段：老配置写的是 "active"，新配置写 "enabled"。
    if (obj.contains(QStringLiteral("enabled")))
        m_enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    else
        m_enabled = obj.value(QStringLiteral("active")).toBool(true);
    // 旧配置没有可触发属性，按可触发处理，保持兼容。
    m_triggerable = obj.value(QStringLiteral("triggerable")).toBool(true);
    setPayload(EventPayload::fromJson(obj.value(QStringLiteral("payload")).toObject()));
    m_ui = UiVisualSpec::fromJson(obj.value(QStringLiteral("ui")).toObject());
    // 身份/颜色属于领域属性，始终以主字段为准，快照中镜像给 UI。
    m_ui = uiSnapshot();
    return true;
}

EventSnapshot EventBase::snapshot() const
{
    EventSnapshot s;
    s.id = m_id;
    s.name = m_name;
    s.typeId = m_typeId;
    s.color = m_color;
    s.triggerTimeMs = m_triggerTimeMs;
    s.payload = m_payload;
    s.enabled = m_enabled;
    s.triggerable = m_triggerable;
    s.ui = uiSnapshot();
    return s;
}

} // namespace ls
