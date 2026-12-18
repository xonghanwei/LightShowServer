#ifndef LS_QUEUE_H
#define LS_QUEUE_H

#include "Interfaces.h"

#include <QSet>
#include <vector>

namespace ls {

/**
 * 队列公共基类：事件容器 + 类型兼容校验 + 时间触发匹配。
 * 对象创建后由 QueueRuntime 移入独立线程；触发比对在线程内执行。
 * 容器内的事件始终按 triggerTimeMs 升序排列（稳定排序，时间相同保持添加顺序）。
 */
class QueueBase : public IQueue {
    Q_OBJECT
public:
    explicit QueueBase(QString typeId, QObject *parent = nullptr);

    QString id() const override { return m_id; }
    void setId(const QString &id) override;
    QString name() const override { return m_name; }
    void setName(const QString &name) override;
    QString typeId() const override { return m_typeId; }
    QColor color() const override { return m_color; }
    void setColor(const QColor &color) override;

    /** 使能：未使能的队列不触发任何事件；可在运行中切换。 */
    bool enabled() const override { return m_enabled; }
    Q_INVOKABLE void setEnabled(bool enabled);

    /** 关联网关（项目里的网关 id）：该队列的事件触发内容发给这个网关。 */
    QString gatewayId() const override { return m_gatewayId; }
    void setGatewayId(const QString &gatewayId) override;

    UiVisualSpec uiSpec() const override { return m_ui; }
    void setUiSpec(const UiVisualSpec &spec) override;
    UiVisualSpec uiSnapshot() const override;

    int addEvent(IEvent *event) override;
    bool removeEvent(const QString &eventId) override;
    IEvent *findEvent(const QString &eventId) const override;
    QList<IEvent *> events() const override;
    void setRuntimeState(ClockState state, qint64 currentMs) override;

    QJsonObject toJson() const override;
    bool fromJson(const QJsonObject &obj) override;
    QueueSnapshot snapshot() const override;

    /** 单次/循环触发模式。 */
    bool loopMode() const { return m_loopMode; }
    void setLoopMode(bool loop) { m_loopMode = loop; }

    /** 项目表演区间（绝对时刻）：区间外的事件灰显且不触发。 */
    Q_INVOKABLE void setShowWindow(qint64 startMs, qint64 endMs);

    /** 由时钟 tick 驱动；跨线程通过 QueuedConnection 调用。 */
    Q_INVOKABLE void onClockTick(qint64 nowMs, qint64 prevMs);

    /** 队列启停（在队列线程内执行）。 */
    Q_INVOKABLE void startWorker();
    Q_INVOKABLE void stopWorker();

signals:
    void eventTriggered(const QString &eventId, const ls::EventPayload &payload);

private slots:
    void onEventTimeChanged(const QString &eventId, qint64 newTimeMs);

private:
    void evaluateTick(qint64 nowMs, qint64 prevMs);
    void sortEvents();
    /** 重建发送消息队列：事件触发消息按触发时间升序排列，到点依次出队发送。 */
    void rebuildSendQueue();

    QString m_id;
    QString m_name;
    QString m_typeId;
    QColor m_color;
    ClockState m_state = ClockState::Stopped;
    qint64 m_currentMs = 0;
    bool m_loopMode = true;
    bool m_enabled = true;              // 使能：未使能的队列不触发事件
    qint64 m_showStartMs = -1;          // 项目表演开始时刻，<0 表示未设置
    qint64 m_showEndMs = -1;            // 项目表演结束时刻，<0 表示未设置
    std::vector<std::unique_ptr<IEvent>> m_events;
    /** 发送消息队列：按触发时间升序的事件 id，触发时从这里依次出队发送。 */
    std::vector<QString> m_sendQueue;
    QString m_gatewayId;            // 关联网关（项目里的网关 id），空=用项目默认网关
    QSet<QString> m_fired;
    UiVisualSpec m_ui;
};

#define LS_DECLARE_QUEUE_CLASS(ClassName, TypeId)                              \
    class ClassName : public QueueBase {                                        \
    public:                                                                     \
        explicit ClassName(QObject *parent = nullptr)                           \
            : QueueBase(showTypeIdToString(TypeId), parent) {}                   \
    };

LS_DECLARE_QUEUE_CLASS(AudioVideoQueue, ShowTypeId::AudioVideo)
LS_DECLARE_QUEUE_CLASS(PowerQueue,       ShowTypeId::Power)
LS_DECLARE_QUEUE_CLASS(LightQueue,       ShowTypeId::Light)
LS_DECLARE_QUEUE_CLASS(SoundQueue,       ShowTypeId::Sound)
LS_DECLARE_QUEUE_CLASS(LaserQueue,       ShowTypeId::Laser)
LS_DECLARE_QUEUE_CLASS(MechanicalQueue,  ShowTypeId::Mechanical)
LS_DECLARE_QUEUE_CLASS(WaterQueue,       ShowTypeId::Water)
LS_DECLARE_QUEUE_CLASS(LedScreenQueue,   ShowTypeId::LedScreen)
LS_DECLARE_QUEUE_CLASS(CustomQueue,      ShowTypeId::Custom)

#undef LS_DECLARE_QUEUE_CLASS

} // namespace ls

#endif // LS_QUEUE_H
