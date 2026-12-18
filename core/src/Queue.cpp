#include "lightshow/Queue.h"

#include "lightshow/Registry.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>

#include <algorithm>

namespace ls {

QueueBase::QueueBase(QString typeId, QObject *parent)
    : IQueue(parent)
    , m_typeId(std::move(typeId))
    , m_color(defaultColorFor(showTypeIdFromString(m_typeId)))
    , m_ui(defaultQueueUi(m_typeId))
{
}

void QueueBase::setId(const QString &id)
{
    if (m_id == id)
        return;
    m_id = id;
    m_ui.id = id;
    emit propertyChanged();
}

void QueueBase::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    m_ui.name = name;
    emit propertyChanged();
    emit uiChanged();
}

void QueueBase::setColor(const QColor &color)
{
    if (m_color == color)
        return;
    m_color = color;
    m_ui.color = color;
    emit propertyChanged();
    emit uiChanged();
}

UiVisualSpec QueueBase::uiSnapshot() const
{
    UiVisualSpec result = m_ui;
    result.elementType = QStringLiteral("queue");
    result.typeId = m_typeId;
    result.id = m_id;
    result.name = m_name;
    result.color = m_color;
    return result;
}

void QueueBase::setUiSpec(const UiVisualSpec &spec)
{
    if (m_ui == spec)
        return;
    m_ui = spec;
    if (!spec.id.isEmpty())
        m_id = spec.id;
    m_name = spec.name;
    m_color = spec.color;
    emit propertyChanged();
    emit uiChanged();
}

void QueueBase::setGatewayId(const QString &gatewayId)
{
    if (m_gatewayId == gatewayId)
        return;
    m_gatewayId = gatewayId;
    emit propertyChanged();
}

void QueueBase::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit propertyChanged();
}

int QueueBase::addEvent(IEvent *event)
{
    if (!event)
        return ErrEventTypeMismatch;
    if (!ShowTypeRegistry::instance().isCompatible(m_typeId, event->typeId()))
        return ErrEventTypeMismatch;
    const QString id = event->id();
    if (id.isEmpty() || findEvent(id))
        return ErrProjectInvalid;
    if (event->parent() != this)
        event->setParent(this);
    connect(event, &IEvent::triggerTimeChanged, this, &QueueBase::onEventTimeChanged,
            Qt::UniqueConnection);
    m_events.push_back(std::unique_ptr<IEvent>(event));
    sortEvents();
    rebuildSendQueue();
    emit eventAdded(id);
    return Ok;
}

bool QueueBase::removeEvent(const QString &eventId)
{
    for (auto it = m_events.begin(); it != m_events.end(); ++it) {
        if ((*it)->id() == eventId) {
            m_events.erase(it);
            m_fired.remove(eventId);
            rebuildSendQueue();
            emit eventRemoved(eventId);
            return true;
        }
    }
    return false;
}

IEvent *QueueBase::findEvent(const QString &eventId) const
{
    for (const auto &event : m_events) {
        if (event && event->id() == eventId)
            return event.get();
    }
    return nullptr;
}

QList<IEvent *> QueueBase::events() const
{
    QList<IEvent *> result;
    result.reserve(m_events.size());
    for (const auto &event : m_events)
        result.append(event.get());
    return result;
}

void QueueBase::setRuntimeState(ClockState state, qint64 currentMs)
{
    m_state = state;
    m_currentMs = currentMs;
}

void QueueBase::sortEvents()
{
    // 稳定排序：触发时间升序；时间相同时保持添加顺序，保证触发顺序可预测。
    std::stable_sort(m_events.begin(), m_events.end(),
                     [](const std::unique_ptr<IEvent> &a, const std::unique_ptr<IEvent> &b) {
                         return a->triggerTimeMs() < b->triggerTimeMs();
                     });
}

void QueueBase::rebuildSendQueue()
{
    // 发送消息队列：与事件列表同序（触发时间升序），触发时从这里依次出队。
    m_sendQueue.clear();
    m_sendQueue.reserve(m_events.size());
    for (const auto &event : m_events) {
        if (event)
            m_sendQueue.push_back(event->id());
    }
}

void QueueBase::onEventTimeChanged(const QString &eventId, qint64 newTimeMs)
{
    Q_UNUSED(eventId)
    Q_UNUSED(newTimeMs)
    sortEvents();
    rebuildSendQueue();
    emit eventsReordered(); // 通知 UI/Web 快照顺序已变化
}

void QueueBase::startWorker()
{
    m_fired.clear();
    m_state = ClockState::Running;
}

void QueueBase::stopWorker()
{
    m_state = ClockState::Stopped;
    m_fired.clear();
}

void QueueBase::setShowWindow(qint64 startMs, qint64 endMs)
{
    m_showStartMs = startMs;
    m_showEndMs = endMs;
}

void QueueBase::onClockTick(qint64 nowMs, qint64 prevMs)
{
    if (m_state != ClockState::Running || !m_enabled)
        return; // 未使能的队列不触发任何事件
    evaluateTick(nowMs, prevMs);
}

void QueueBase::evaluateTick(qint64 nowMs, qint64 prevMs)
{
    m_currentMs = nowMs;

    // 跨循环零点：拆成 [prev, duration) 与 [0, now] 两段。
    const bool wrapped = nowMs < prevMs;
    if (wrapped && m_loopMode)
        m_fired.clear(); // 新的一轮：先清空再匹配，保证 [0, now] 的事件能触发
    // 发送消息队列：按触发时间升序，比较时间，到点的出队发送。
    for (const QString &eventId : m_sendQueue) {
        IEvent *event = findEvent(eventId);
        if (!event || !event->enabled() || !event->triggerable())
            continue; // 未使能或不可触发的事件都不触发
        const qint64 t = event->triggerTimeMs();
        // 事件卡片越出项目表演区间时灰显，这里同步拦截触发。
        const qint64 absoluteMs = (m_showStartMs >= 0 ? m_showStartMs : 0) + t;
        if ((m_showStartMs >= 0 && absoluteMs < m_showStartMs)
            || (m_showEndMs >= 0 && absoluteMs > m_showEndMs))
            continue;
        bool matched = false;
        if (wrapped)
            matched = (t > prevMs) || (t <= nowMs);
        else
            matched = (t > prevMs) && (t <= nowMs);

        if (!matched || m_fired.contains(event->id()))
            continue; // 同一轮/单次模式只触发一次
        m_fired.insert(event->id());
        emit eventTriggered(event->id(), event->payload());
    }
}

QJsonObject QueueBase::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), m_id);
    obj.insert(QStringLiteral("name"), m_name);
    obj.insert(QStringLiteral("type"), m_typeId);
    obj.insert(QStringLiteral("color"), colorToString(m_color));
    obj.insert(QStringLiteral("loop"), m_loopMode);
    obj.insert(QStringLiteral("enabled"), m_enabled);
    obj.insert(QStringLiteral("gateway"), m_gatewayId);
    QJsonArray events;
    for (const auto &event : m_events)
        events.append(event->toJson());
    obj.insert(QStringLiteral("events"), events);
    obj.insert(QStringLiteral("ui"), uiSnapshot().toJson());
    return obj;
}

bool QueueBase::fromJson(const QJsonObject &obj)
{
    if (obj.isEmpty())
        return false;
    m_id = obj.value(QStringLiteral("id")).toString();
    m_name = obj.value(QStringLiteral("name")).toString();
    m_color = colorFromString(obj.value(QStringLiteral("color")).toString(), m_color);
    m_loopMode = obj.value(QStringLiteral("loop")).toBool(true);
    // 关联网关：老项目没有这个字段，保持为空（用项目默认网关）。
    m_gatewayId = obj.value(QStringLiteral("gateway")).toString();
    // 兼容旧版字段：老配置写的是 "active"，新配置写 "enabled"。
    if (obj.contains(QStringLiteral("enabled")))
        m_enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    else
        m_enabled = obj.value(QStringLiteral("active")).toBool(true);
    m_fired.clear();
    m_events.clear();

    const QJsonArray events = obj.value(QStringLiteral("events")).toArray();
    for (const auto &value : events) {
        const QJsonObject eventObj = value.toObject();
        const QString type = eventObj.value(QStringLiteral("type")).toString(m_typeId);
        if (!ShowTypeRegistry::instance().isCompatible(m_typeId, type))
            continue; // 类型不匹配事件直接丢弃，由调用方记录日志
        auto event = ShowTypeRegistry::instance().createEvent(type);
        if (!event || !event->fromJson(eventObj))
            continue;
        addEvent(event.release()); // addEvent 拥有所有权
    }
    // 项目文件未写 ui（或只写了部分字段）时，沿用队列的默认可视规格，
    // 其中 sizePx.width 即队列事件轨道的像素宽度。
    const QJsonObject uiObj = obj.value(QStringLiteral("ui")).toObject();
    if (!uiObj.isEmpty()) {
        UiVisualSpec parsed = UiVisualSpec::fromJson(uiObj);
        if (!uiObj.contains(QStringLiteral("widthPx")))
            parsed.sizePx.setWidth(m_ui.sizePx.width());
        if (!uiObj.contains(QStringLiteral("heightPx")))
            parsed.sizePx.setHeight(m_ui.sizePx.height());
        m_ui = parsed;
    }
    m_ui = uiSnapshot();
    sortEvents();
    return true;
}

QueueSnapshot QueueBase::snapshot() const
{
    QueueSnapshot s;
    s.id = m_id;
    s.name = m_name;
    s.typeId = m_typeId;
    s.color = m_color;
    s.state = m_state;
    s.currentMs = m_currentMs;
    s.enabled = m_enabled;
    for (const auto &event : m_events) {
        ls::EventSnapshot snapshot = event->snapshot();
        snapshot.triggered = m_fired.contains(event->id());
        s.events.append(snapshot);
    }
    s.ui = uiSnapshot();
    return s;
}

} // namespace ls
