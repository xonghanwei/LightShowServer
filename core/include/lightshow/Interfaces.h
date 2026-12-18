#ifndef LS_INTERFACES_H
#define LS_INTERFACES_H

#include "Common.h"

#include <QObject>

namespace ls {

/** 事件抽象：队列类型由 descriptor 决定，事件类型必须与队列兼容。 */
class IEvent : public QObject, public IUiElement {
    Q_OBJECT
public:
    explicit IEvent(QObject *parent = nullptr) : QObject(parent) {}
    ~IEvent() override = default;

    virtual QString id() const = 0;
    virtual void setId(const QString &id) = 0;
    virtual QString name() const = 0;
    virtual void setName(const QString &name) = 0;
    virtual QString typeId() const = 0;               // 与队列类型对应的事件类型
    virtual QColor color() const = 0;
    virtual void setColor(const QColor &color) = 0;
    virtual qint64 triggerTimeMs() const = 0;
    virtual void setTriggerTimeMs(qint64 ms) = 0;
    virtual EventPayload payload() const = 0;
    virtual void setPayload(const EventPayload &payload) = 0;
    virtual bool enabled() const = 0;                 // 使能：未使能的事件不触发
    virtual void setEnabled(bool enabled) = 0;
    virtual bool triggerable() const = 0;             // 可触发：与使能独立，关闭时灰显且不触发
    virtual void setTriggerable(bool triggerable) = 0;

    virtual QJsonObject toJson() const = 0;
    virtual bool fromJson(const QJsonObject &obj) = 0;
    virtual EventSnapshot snapshot() const = 0;

signals:
    /** 触发时间被修改；所属队列据此重新按时间排序。 */
    void triggerTimeChanged(const QString &eventId, qint64 newTimeMs);
    /** UI 属性（大小/颜色/名称/位置等）被修改。 */
    void uiChanged();
};

/** 队列抽象：既是组件，也是事件的容器；每个队列运行在自己的线程。 */
class IQueue : public QObject, public IUiElement {
    Q_OBJECT
public:
    explicit IQueue(QObject *parent = nullptr) : QObject(parent) {}
    ~IQueue() override = default;

    virtual QString id() const = 0;
    virtual void setId(const QString &id) = 0;
    virtual QString name() const = 0;
    virtual void setName(const QString &name) = 0;
    virtual QString typeId() const = 0;
    virtual QColor color() const = 0;
    virtual void setColor(const QColor &color) = 0;
    virtual bool enabled() const = 0;                 // 使能：未使能的队列不触发任何事件
    virtual void setEnabled(bool enabled) = 0;
    /** 关联网关（项目里的网关 id）：队列的事件触发内容发给这个网关；空=用项目默认网关。 */
    virtual QString gatewayId() const = 0;
    virtual void setGatewayId(const QString &gatewayId) = 0;

    virtual int addEvent(IEvent *event) = 0;          // 返回 ErrorCode
    virtual bool removeEvent(const QString &eventId) = 0;
    virtual IEvent *findEvent(const QString &eventId) const = 0;
    virtual QList<IEvent *> events() const = 0;
    virtual void setRuntimeState(ClockState state, qint64 currentMs) = 0;

    virtual QJsonObject toJson() const = 0;
    virtual bool fromJson(const QJsonObject &obj) = 0;
    virtual QueueSnapshot snapshot() const = 0;

signals:
    void eventAdded(const QString &eventId);
    void eventRemoved(const QString &eventId);
    void eventsReordered(); // 事件触发时间变化后已重新按时间升序排列
    void propertyChanged();
    void uiChanged();
};

/** 全局时间计数器抽象：内置时钟与外部同步时间戳时钟共用接口。 */
class IClockSource : public QObject {
    Q_OBJECT
public:
    explicit IClockSource(QObject *parent = nullptr) : QObject(parent) {}
    ~IClockSource() override = default;

    virtual QString id() const = 0;
    virtual qint64 currentMs() const = 0;
    virtual qint64 durationMs() const = 0;
    virtual void setDurationMs(qint64 ms) = 0;
    virtual ClockState state() const = 0;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void pause() = 0;
    virtual void seek(qint64 ms) = 0;

signals:
    void tick(qint64 nowMs, qint64 prevMs);
    void stateChanged(ls::ClockState state);
    void durationChanged(qint64 ms);
};

/** 通信适配抽象：TCP / UDP / WebSocket / MQTT 共用。 */
class IProtocolAdapter : public QObject {
    Q_OBJECT
public:
    explicit IProtocolAdapter(QObject *parent = nullptr) : QObject(parent) {}
    ~IProtocolAdapter() override = default;

    virtual QString protocol() const = 0;
    virtual bool open(const QString &host, quint16 port, bool serverMode) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual bool send(const QByteArray &data) = 0;

signals:
    void bytesReceived(const QByteArray &data);
    void openChanged(bool open);
};

/** 网关抽象：事件的触发内容经控制点表转换为指令后交给网关发送。 */
class IGateway : public QObject {
    Q_OBJECT
public:
    explicit IGateway(QObject *parent = nullptr) : QObject(parent) {}
    ~IGateway() override = default;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual QString protocol() const = 0;
    virtual bool isEnabled() const = 0;
    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual CommandResult submit(const CommandRequest &request) = 0;

signals:
    void openChanged(bool open);
    void commandCompleted(const ls::CommandResult &result);
};

/** 外部控制请求/响应（showctl/1 信封的领域表示）。 */
struct ControlRequest {
    QString proto;
    QString type;
    int seq = 0;
    QVariantMap data;
};

struct ControlResponse {
    int seq = 0;
    int code = Ok;
    QVariantMap data;
};

class IControlServer : public QObject {
    Q_OBJECT
public:
    explicit IControlServer(QObject *parent = nullptr) : QObject(parent) {}
    ~IControlServer() override = default;

    virtual QString protocol() const = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    virtual QString endpoint() const = 0;
    virtual void reply(const ControlResponse &response) = 0;

signals:
    void requestReceived(const ls::ControlRequest &request);
};

} // namespace ls

Q_DECLARE_METATYPE(ls::ControlRequest)
Q_DECLARE_METATYPE(ls::ControlResponse)

#endif // LS_INTERFACES_H
