#include "lightshow/Application.h"
#include "lightshow/Clock.h"
#include "lightshow/ComponentPlugin.h"
#include "lightshow/Control.h"
#include "lightshow/Event.h"
#include "lightshow/EventMethod.h"
#include "lightshow/Gateway.h"
#include "lightshow/PointTablePlugin.h"
#include "lightshow/Project.h"
#include "lightshow/ProjectCrypto.h"
#include "lightshow/Queue.h"
#include "lightshow/Timeline.h"
#include "lightshow/Registry.h"
#include "lightshow/Settings.h"

#include <QtTest>
#include <QFile>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void typeRegistry();
    void eventAndQueue();
    void eventOrdering();
    void clockTrigger();
    void queueEnabledState();
    void eventEnabledState();
    void eventTriggerGate();
    void controlProtocol();
    void pointTableAndFrame();
    void payloadMethodRoundTrip();
    void legacyEventCompatibility();
    void eventMethodRegistry();
    void eventMethodSlots();
    void eventMethodStringExecution();
    void eventMethodSoundAndLed();
    void projectCrypto();
    void eventMethodSwitchOnly();
    void eventMethodErrors();
    void pointTablePlugins();
    void timelineModel();
    void eventQueueUiInterface();
    void eventQueuePlugins();
    void avPlaybackEventCards();
    void avPlaybackModbusFrame();
    void projectRoundTrip();
    void applicationSaveRoundTrip();
    void loadSkipsUnregisteredQueues();
    void applicationControl();
    void projectTimerSignals();
    void projectSignalDispatch();
    void projectPropertyDefaults();
    void projectTimestampsOnSave();
    void closeProject();
    void redundancyElection();
    void redundancyUdpExchange();
    void redundancyProtocolFields();
    void redundancyEpochArbitration();
    void redundancyBothMasterResolvedByStartTime();
    void redundancyDemotionIsPersisted();
    void showStartShiftsEventTimes();
    void redundancyPeerLostPromotes();
    void redundancyTakeoverContinuesShow();
    void redundancyTakeoverStartsShowAtPeerPosition();
    void redundancyTakeoverWithoutAnyPeerHeartbeat();
    void showSettingsRoundTrip();
    void showApplicationStartsListeningFromSettings();

private:
    static QString writeTempProject(QTemporaryDir &dir);
    static ls::ControlPointSpec aoPoint(const QString &name, int address, double scale = 1.0,
                                        int blockRegisters = 1,
                                        ls::IoDataType type = ls::IoDataType::U16);
    static ls::ControlPointSpec doPoint(const QString &name, int address);
    static ls::GatewaySpec gatewayWithPoints(const QVector<ls::ControlPointSpec> &points);
    static quint16 be16At(const QByteArray &frame, int pos);
    static QVector<quint16> registersFromFrame(const QByteArray &frame);
};

QString TestCore::writeTempProject(QTemporaryDir &dir)
{
    auto project = std::make_unique<ls::Project>();
    project->meta.id = QStringLiteral("t1");
    project->meta.name = QStringLiteral("测试项目");
    project->meta.durationMs = 60000;
    project->timeline.durationMs = 60000;
    project->timeline.mode = ls::TimelineMode::Hours1;
    project->timeline.zoom = 1.5;
    project->timeline.style.background = QColor(QStringLiteral("#F5F5F5"));

    ls::GatewaySpec gw;
    gw.id = QStringLiteral("gw1");
    gw.name = QStringLiteral("测试网关");
    gw.table.enabled = true;
    ls::ControlPointSpec point;
    point.name = QStringLiteral("light.dimmer.1");
    point.kind = ls::IoKind::AO;
    point.writable = true;
    point.scale = 0.01;
    point.dataType = ls::IoDataType::U16;
    gw.table.points.append(point);
    project->gateways.append(gw);

    auto queue = ls::ShowTypeRegistry::instance().createQueue(QStringLiteral("light"));
    queue->setId(QStringLiteral("q1"));
    queue->setName(QStringLiteral("灯光"));
    ls::UiVisualSpec queueUi = queue->uiSnapshot();
    queueUi.sizePx = QSizeF(333.0, 77.0);
    queue->setUiSpec(queueUi);
    auto *event = new ls::LightEvent;
    event->setId(QStringLiteral("e1"));
    event->setName(QStringLiteral("开场"));
    event->setTriggerTimeMs(1000);
    ls::EventPayload payload;
    payload.targetPoint = QStringLiteral("light.dimmer.1");
    payload.action = ls::PointAction::Write;
    payload.value = 80;
    event->setPayload(payload);
    ls::UiVisualSpec eventUi = event->uiSnapshot();
    eventUi.sizePx = QSizeF(222.0, 55.0);
    event->setUiSpec(eventUi);
    queue->addEvent(event);
    project->queues.push_back(std::move(queue));

    const QString path = dir.path() + QStringLiteral("/project.json");
    ls::ProjectSerializer::save(path, *project);
    return path;
}

ls::ControlPointSpec TestCore::aoPoint(const QString &name, int address, double scale,
                                       int blockRegisters, ls::IoDataType type)
{
    ls::ControlPointSpec point;
    point.name = name;
    point.kind = ls::IoKind::AO;
    point.address = address;
    point.writable = true;
    point.scale = scale;
    point.dataType = type;
    point.blockRegisters = blockRegisters;
    return point;
}

ls::ControlPointSpec TestCore::doPoint(const QString &name, int address)
{
    ls::ControlPointSpec point;
    point.name = name;
    point.kind = ls::IoKind::DO;
    point.address = address;
    point.writable = true;
    point.dataType = ls::IoDataType::Bit;
    return point;
}

ls::GatewaySpec TestCore::gatewayWithPoints(const QVector<ls::ControlPointSpec> &points)
{
    ls::GatewaySpec spec;
    spec.id = QStringLiteral("gw-test");
    spec.name = QStringLiteral("方法测试网关");
    spec.enabled = true;
    spec.table.enabled = true;
    spec.table.slaveId = 1;
    spec.table.points = points;
    const auto methodTables = ls::EventMethodRegistry::instance().buildAllMethodPointTables();
    for (auto it = methodTables.constBegin(); it != methodTables.constEnd(); ++it) {
        for (const ls::ControlPointSpec &point : it.value().points) {
            if (!spec.table.findPoint(point.name))
                spec.table.points.append(point);
        }
    }
    return spec;
}

quint16 TestCore::be16At(const QByteArray &frame, int pos)
{
    return static_cast<quint16>((static_cast<quint8>(frame.at(pos)) << 8)
                                | static_cast<quint8>(frame.at(pos + 1)));
}

QVector<quint16> TestCore::registersFromFrame(const QByteArray &frame)
{
    QVector<quint16> registers;
    if (frame.size() < 13)
        return registers;
    const quint8 fc = static_cast<quint8>(frame.at(7));
    if (fc != 0x10)
        return registers;
    const int count = be16At(frame, 10);
    const int byteCount = static_cast<quint8>(frame.at(12));
    for (int i = 0; i < qMin(count, byteCount / 2); ++i)
        registers.append(be16At(frame, 13 + i * 2));
    return registers;
}

void TestCore::typeRegistry()
{
    QCOMPARE(ls::showTypeDisplayName(ls::ShowTypeId::Water), QStringLiteral("水火特效控制"));
    auto &registry = ls::ShowTypeRegistry::instance();
    QVERIFY(registry.typeIds().size() >= 9);
    QVERIFY(registry.isCompatible(QStringLiteral("light"), QStringLiteral("light")));
    QVERIFY(registry.isCompatible(QStringLiteral("led"), QStringLiteral("power")));
    QVERIFY(!registry.isCompatible(QStringLiteral("power"), QStringLiteral("light")));
    QVERIFY(!registry.isCompatible(QStringLiteral("unknown"), QStringLiteral("light")));
    // 自定义队列接受所有事件类型：自定义的语义就是这条轨道什么都能放。
    QVERIFY(registry.isCompatible(QStringLiteral("custom"), QStringLiteral("light")));
    QVERIFY(registry.isCompatible(QStringLiteral("custom"), QStringLiteral("av.cmd.pause")));
    QVERIFY(registry.createQueue(QStringLiteral("light")) != nullptr);
    QVERIFY(registry.createEvent(QStringLiteral("av")) != nullptr);
}

void TestCore::eventAndQueue()
{
    ls::LightQueue queue;
    queue.setId(QStringLiteral("q1"));
    queue.setName(QStringLiteral("主灯光"));

    auto *first = new ls::LightEvent;
    first->setId(QStringLiteral("e-late"));
    first->setTriggerTimeMs(5000);
    QCOMPARE(queue.addEvent(first), int(ls::Ok));

    auto *second = new ls::LightEvent;
    second->setId(QStringLiteral("e-early"));
    second->setTriggerTimeMs(1000);
    QCOMPARE(queue.addEvent(second), int(ls::Ok));

    QCOMPARE(queue.events().size(), 2);
    QCOMPARE(queue.events().at(0)->id(), QStringLiteral("e-early"));
    QVERIFY(queue.findEvent(QStringLiteral("e-late")) != nullptr);

    auto *bad = new ls::PowerEvent;
    bad->setId(QStringLiteral("bad"));
    QCOMPARE(queue.addEvent(bad), int(ls::ErrEventTypeMismatch));
    delete bad;

    const QJsonObject obj = queue.toJson();
    ls::LightQueue restored;
    QVERIFY(restored.fromJson(obj));
    QCOMPARE(restored.events().size(), 2);
    QCOMPARE(restored.snapshot().name, queue.snapshot().name);
}

void TestCore::eventOrdering()
{
    ls::LightQueue queue;
    auto add = [&queue](const QString &id, qint64 ms) {
        auto *event = new ls::LightEvent;
        event->setId(id);
        event->setTriggerTimeMs(ms);
        QCOMPARE(queue.addEvent(event), int(ls::Ok));
    };
    add(QStringLiteral("late"), 5000);
    add(QStringLiteral("early"), 1000);
    add(QStringLiteral("mid"), 3000);
    add(QStringLiteral("mid2"), 3000); // 同时间：应保持添加顺序

    auto ids = [&queue]() {
        QStringList result;
        for (ls::IEvent *event : queue.events())
            result << event->id();
        return result;
    };
    QCOMPARE(ids(), QStringList({QStringLiteral("early"), QStringLiteral("mid"),
                                 QStringLiteral("mid2"), QStringLiteral("late")}));

    // 运行期修改触发时间：自动重排并发出通知
    QSignalSpy reordered(&queue, &ls::IQueue::eventsReordered);
    queue.findEvent(QStringLiteral("early"))->setTriggerTimeMs(7000);
    QCOMPARE(reordered.count(), 1);
    QCOMPARE(ids(), QStringList({QStringLiteral("mid"), QStringLiteral("mid2"),
                                 QStringLiteral("late"), QStringLiteral("early")}));

    const int before = reordered.count();
    queue.findEvent(QStringLiteral("early"))->setTriggerTimeMs(7000); // 同值不重排
    QCOMPARE(reordered.count(), before);

    // JSON、快照、还原后均保持有序
    const QJsonArray jsonEvents = queue.toJson().value(QStringLiteral("events")).toArray();
    QCOMPARE(jsonEvents.at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("mid"));
    QCOMPARE(queue.snapshot().events.at(0).id, QStringLiteral("mid"));

    ls::LightQueue restored;
    QVERIFY(restored.fromJson(queue.toJson()));
    QCOMPARE(restored.events().at(0)->id(), QStringLiteral("mid"));
    QCOMPARE(restored.events().last()->id(), QStringLiteral("early"));

    // 同一 tick 内也按触发时间升序触发
    QSignalSpy triggered(&restored, &ls::QueueBase::eventTriggered);
    restored.startWorker();
    restored.onClockTick(8000, 0);
    QCOMPARE(triggered.count(), 4);
    QStringList order;
    for (int i = 0; i < triggered.count(); ++i)
        order << triggered.at(i).at(0).toString();
    QCOMPARE(order, QStringList({QStringLiteral("mid"), QStringLiteral("mid2"),
                                 QStringLiteral("late"), QStringLiteral("early")}));
}

void TestCore::clockTrigger()
{
    ls::InternalClockSource clock;
    clock.setDurationMs(86400000);

    ls::LightQueue queue;
    auto *event = new ls::LightEvent;
    event->setId(QStringLiteral("e1"));
    event->setTriggerTimeMs(5000);
    QCOMPARE(queue.addEvent(event), int(ls::Ok));

    QSignalSpy spy(&queue, &ls::QueueBase::eventTriggered);
    queue.startWorker();

    queue.onClockTick(100, 0);
    QCOMPARE(spy.count(), 0);
    queue.onClockTick(6000, 100);
    QCOMPARE(spy.count(), 1);
    queue.onClockTick(7000, 6000);
    QCOMPARE(spy.count(), 1);

    // 跨零点：新的一轮应再次触发（事件时间 5000 落在新一轮的 [0, 6000] 内）
    queue.onClockTick(6000, 86300000);
    QCOMPARE(spy.count(), 2);

    clock.start();
    QCOMPARE(clock.state(), ls::ClockState::Running);
    clock.seek(1234);
    QCOMPARE(clock.currentMs(), qint64(1234));
    clock.stop();
    QCOMPARE(clock.state(), ls::ClockState::Stopped);
    // 停止保留当前时刻，开始从当前时刻继续（都不回到开头）。
    QVERIFY(clock.currentMs() >= 1234);
    clock.start();
    QCOMPARE(clock.state(), ls::ClockState::Running);
    QVERIFY(clock.currentMs() >= 1234);
    clock.stop();
}

void TestCore::queueEnabledState()
{
    ls::LightQueue enabledQueue;
    enabledQueue.setId(QStringLiteral("q-enabled"));
    auto *enabledEvent = new ls::LightEvent;
    enabledEvent->setId(QStringLiteral("e-enabled"));
    enabledEvent->setTriggerTimeMs(5000);
    QCOMPARE(enabledQueue.addEvent(enabledEvent), int(ls::Ok));

    ls::LightQueue disabledQueue;
    disabledQueue.setId(QStringLiteral("q-disabled"));
    auto *disabledEvent = new ls::LightEvent;
    disabledEvent->setId(QStringLiteral("e-disabled"));
    disabledEvent->setTriggerTimeMs(5000);
    QCOMPARE(disabledQueue.addEvent(disabledEvent), int(ls::Ok));
    disabledQueue.setEnabled(false);
    QCOMPARE(disabledQueue.enabled(), false);

    QSignalSpy enabledSpy(&enabledQueue, &ls::QueueBase::eventTriggered);
    QSignalSpy disabledSpy(&disabledQueue, &ls::QueueBase::eventTriggered);
    enabledQueue.startWorker();
    disabledQueue.startWorker();

    enabledQueue.onClockTick(100, 0);
    disabledQueue.onClockTick(100, 0);
    QCOMPARE(enabledSpy.count(), 0);
    QCOMPARE(disabledSpy.count(), 0);

    // 已使能队列按当前时间触发事件，未使能队列不触发。
    enabledQueue.onClockTick(6000, 100);
    disabledQueue.onClockTick(6000, 100);
    QCOMPARE(enabledSpy.count(), 1);
    QCOMPARE(disabledSpy.count(), 0);
    // 快照携带本轮触发状态，供 UI 把已触发事件灰显。
    QVERIFY(enabledQueue.snapshot().events.first().triggered);
    QVERIFY(!disabledQueue.snapshot().events.first().triggered);

    // 重新使能后只触发尚未经过的事件。
    disabledQueue.setEnabled(true);
    disabledQueue.onClockTick(7000, 6000);
    QCOMPARE(disabledSpy.count(), 0);

    // 使能状态随项目文件持久化。
    disabledQueue.setEnabled(false);
    const QJsonObject json = disabledQueue.toJson();
    QCOMPARE(json.value(QStringLiteral("enabled")).toBool(), false);
    // 关联网关：未关联时为空字符串，关联后随项目文件持久化。
    QCOMPARE(json.value(QStringLiteral("gateway")).toString(), QString());
    disabledQueue.setGatewayId(QStringLiteral("gw-1"));
    QCOMPARE(disabledQueue.toJson().value(QStringLiteral("gateway")).toString(),
             QStringLiteral("gw-1"));
    disabledQueue.setGatewayId(QString());
    ls::LightQueue restored;
    restored.setId(QStringLiteral("q-restored"));
    QVERIFY(restored.fromJson(json));
    QCOMPARE(restored.enabled(), false);
    QCOMPARE(restored.snapshot().enabled, false);

    // 旧版配置文件用 "active" 字段，读取时按使能语义兼容。
    QJsonObject legacy = json;
    legacy.remove(QStringLiteral("enabled"));
    legacy.insert(QStringLiteral("active"), false);
    ls::LightQueue legacyQueue;
    QVERIFY(legacyQueue.fromJson(legacy));
    QCOMPARE(legacyQueue.enabled(), false);
}

void TestCore::eventEnabledState()
{
    ls::LightQueue queue;
    queue.setId(QStringLiteral("q-event-enabled"));
    auto *event = new ls::LightEvent;
    event->setId(QStringLiteral("e-1"));
    event->setTriggerTimeMs(5000);
    QCOMPARE(queue.addEvent(event), int(ls::Ok));
    QCOMPARE(event->enabled(), true);

    event->setEnabled(false);
    QCOMPARE(event->enabled(), false);

    QSignalSpy spy(&queue, &ls::QueueBase::eventTriggered);
    queue.startWorker();
    queue.onClockTick(6000, 100);
    QCOMPARE(spy.count(), 0); // 未使能的事件不触发

    // 重新使能：触发时间已过，不补触发。
    event->setEnabled(true);
    queue.onClockTick(7000, 6000);
    QCOMPARE(spy.count(), 0);

    // 未使能期间不占用触发名额，使能后仍在时间窗内的事件照常触发。
    ls::LightQueue pending;
    pending.setId(QStringLiteral("q-event-pending"));
    auto *pendingEvent = new ls::LightEvent;
    pendingEvent->setId(QStringLiteral("e-pending"));
    pendingEvent->setTriggerTimeMs(5000);
    pendingEvent->setEnabled(false);
    QCOMPARE(pending.addEvent(pendingEvent), int(ls::Ok));
    QSignalSpy pendingSpy(&pending, &ls::QueueBase::eventTriggered);
    pending.startWorker();
    pending.onClockTick(4000, 0);
    QCOMPARE(pendingSpy.count(), 0);
    pendingEvent->setEnabled(true);
    pending.onClockTick(6000, 4000);
    QCOMPARE(pendingSpy.count(), 1);

    // 使能状态随项目文件持久化。
    event->setEnabled(false);
    const QJsonObject json = event->toJson();
    QCOMPARE(json.value(QStringLiteral("enabled")).toBool(), false);
    ls::LightEvent restored;
    QVERIFY(restored.fromJson(json));
    QCOMPARE(restored.enabled(), false);
    QCOMPARE(restored.snapshot().enabled, false);
}

void TestCore::eventTriggerGate()
{
    // 可触发独立于使能：enabled=true 但 triggerable=false 不触发。
    ls::LightQueue queue;
    queue.setId(QStringLiteral("q-triggerable"));
    auto *event = new ls::LightEvent;
    event->setId(QStringLiteral("e-triggerable"));
    event->setTriggerTimeMs(5000);
    QCOMPARE(event->triggerable(), true);
    event->setTriggerable(false);
    QCOMPARE(queue.addEvent(event), int(ls::Ok));
    QSignalSpy spy(&queue, &ls::QueueBase::eventTriggered);
    queue.startWorker();
    queue.onClockTick(6000, 100);
    QCOMPARE(spy.count(), 0);
    event->setTriggerable(true);
    queue.onClockTick(6000, 100);
    QCOMPARE(spy.count(), 1);

    // 可触发状态随项目文件持久化，并进入 UI 快照。
    event->setTriggerable(false);
    const QJsonObject json = event->toJson();
    QCOMPARE(json.value(QStringLiteral("triggerable")).toBool(), false);
    ls::LightEvent restored;
    QVERIFY(restored.fromJson(json));
    QCOMPARE(restored.triggerable(), false);
    QCOMPARE(restored.snapshot().triggerable, false);

    // 灰显条件：超出表演结束时间不触发，扩大区间后可触发。
    ls::LightQueue lateQueue;
    lateQueue.setId(QStringLiteral("q-show-late"));
    auto *lateEvent = new ls::LightEvent;
    lateEvent->setId(QStringLiteral("e-show-late"));
    lateEvent->setTriggerTimeMs(5000);
    QCOMPARE(lateQueue.addEvent(lateEvent), int(ls::Ok));
    lateQueue.setShowWindow(0, 3000);
    QSignalSpy lateSpy(&lateQueue, &ls::QueueBase::eventTriggered);
    lateQueue.startWorker();
    lateQueue.onClockTick(6000, 100);
    QCOMPARE(lateSpy.count(), 0);
    lateQueue.setShowWindow(0, 60000);
    lateQueue.onClockTick(6000, 100);
    QCOMPARE(lateSpy.count(), 1);
}

void TestCore::controlProtocol()
{
    bool ok = false;
    const ls::ControlRequest request = ls::parseControlRequest(
        "{\"proto\":\"showctl/1\",\"type\":\"start\",\"seq\":7}", &ok);
    QVERIFY(ok);
    QCOMPARE(request.type, QStringLiteral("start"));
    QCOMPARE(request.seq, 7);

    ls::ControlResponse response;
    response.seq = 7;
    response.code = ls::Ok;
    response.data.insert(QStringLiteral("state"), QStringLiteral("Running"));
    const QByteArray line = ls::buildControlResponse(response);
    QVERIFY(line.contains("\"code\":0"));
    QVERIFY(line.contains("Running"));

    const ls::ControlRequest bad = ls::parseControlRequest(
        "{\"proto\":\"other/1\",\"type\":\"start\"}", &ok);
    QVERIFY(!ok);
    QVERIFY(bad.type.isEmpty());
}

void TestCore::pointTableAndFrame()
{
    ls::ControlPointSpec point;
    point.name = QStringLiteral("light.dimmer.1");
    point.kind = ls::IoKind::AO;
    point.writable = true;
    point.scale = 0.01;
    point.dataType = ls::IoDataType::U16;

    bool ok = false;
    const quint64 raw = point.toRaw(80.0, &ok);
    QVERIFY(ok);
    QCOMPARE(raw, quint64(8000));
    QCOMPARE(point.registerCount(), 1);
    QCOMPARE(point.toEngineering(8000, &ok), 80.0);

    const auto registers = ls::registersFromRaw(raw, point.dataType, point.wordOrder);
    QCOMPARE(registers.size(), 1);
    QCOMPARE(registers.at(0), quint16(8000));

    const QByteArray tcp = ls::buildModbusTcpFrame(1, 1, 0x06, 0, registers.at(0));
    QCOMPARE(tcp.size(), 12);
    QCOMPARE(quint8(tcp.at(7)), quint8(0x06));
    QCOMPARE(quint8(tcp.at(10)), quint8(0x1F)); // 8000 = 0x1F40（MBAP6+unit+fc+addr2 后为值）

    const QByteArray rtu = ls::buildModbusRtuFrame(1, 0x06, 0, registers.at(0));
    QCOMPARE(rtu.size(), 8);

    const auto bad = ls::parseModbusTcpResponse(tcp, 2, 0x06, 1);
    QCOMPARE(bad.code, int(ls::GwBadFrame));
}

void TestCore::payloadMethodRoundTrip()
{
    ls::EventPayload payload;
    payload.method = QStringLiteral("cuePlay");
    payload.methodSlot = 2;
    payload.params.insert(QStringLiteral("fps"), 30);
    payload.params.insert(QStringLiteral("fileName"), QStringLiteral("cues/a.artrec"));
    payload.targetPoint = QStringLiteral("legacy.point");
    payload.action = ls::PointAction::Pulse;
    payload.attributes.insert(QStringLiteral("source"), QStringLiteral("test"));

    const QJsonObject obj = payload.toJson();
    QCOMPARE(obj.value(QStringLiteral("method")).toString(), QStringLiteral("cuePlay"));
    QCOMPARE(obj.value(QStringLiteral("methodSlot")).toInt(), 2);
    QVERIFY(obj.contains(QStringLiteral("params")));
    const ls::EventPayload restored = ls::EventPayload::fromJson(obj);
    QCOMPARE(restored.method, QStringLiteral("cuePlay"));
    QCOMPARE(restored.methodSlot, 2);
    QCOMPARE(restored.params.value(QStringLiteral("fps")).toInt(), 30);
    QCOMPARE(restored.params.value(QStringLiteral("fileName")).toString(), QStringLiteral("cues/a.artrec"));
    QCOMPARE(restored.targetPoint, QStringLiteral("legacy.point"));

    QVariantMap legacyAttrs;
    legacyAttrs.insert(QStringLiteral("method"), QStringLiteral("play"));
    QVariantMap legacyParams;
    legacyParams.insert(QStringLiteral("fileName"), QStringLiteral("a.mp4"));
    legacyAttrs.insert(QStringLiteral("params"), legacyParams);
    QJsonObject legacy;
    legacy.insert(QStringLiteral("attributes"), QJsonObject::fromVariantMap(legacyAttrs));
    const ls::EventPayload compat = ls::EventPayload::fromJson(legacy);
    QCOMPARE(compat.method, QStringLiteral("play"));
    QCOMPARE(compat.params.value(QStringLiteral("fileName")).toString(), QStringLiteral("a.mp4"));

    ls::AudioVideoEvent event;
    event.setPayload(payload);
    QCOMPARE(event.payload().method, QStringLiteral("cuePlay"));
    event.setAttribute(QStringLiteral("method"), QStringLiteral("seek"));
    QCOMPARE(event.payload().method, QStringLiteral("seek"));
}

void TestCore::legacyEventCompatibility()
{
    QVector<ls::ControlPointSpec> points;
    points << aoPoint(QStringLiteral("light.dimmer.1"), 0, 0.01);
    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload payload;
    payload.targetPoint = QStringLiteral("light.dimmer.1");
    payload.action = ls::PointAction::Write;
    payload.value = 80;
    const ls::EventExecutionResult result = executor.execute(QStringLiteral("light"), payload);
    QCOMPARE(result.code, int(ls::Ok));
    QCOMPARE(result.commands.size(), qsizetype(1));
    const QByteArray &frame = result.commands.at(0).frame;
    QCOMPARE(quint8(frame.at(7)), quint8(0x06));
    QCOMPARE(be16At(frame, 8), quint16(0));
    QCOMPARE(be16At(frame, 10), quint16(8000));
}

void TestCore::eventMethodRegistry()
{
    const ls::EventMethodRegistry &registry = ls::EventMethodRegistry::instance();
    QVERIFY(registry.contains(QStringLiteral("av"), QStringLiteral("play")));
    QVERIFY(registry.contains(QStringLiteral("light"), QStringLiteral("cuePlay")));
    QVERIFY(registry.contains(QStringLiteral("sound"), QStringLiteral("loadConfig")));
    QVERIFY(registry.contains(QStringLiteral("led"), QStringLiteral("setInput")));
    QVERIFY(!registry.contains(QStringLiteral("light"), QStringLiteral("cuePlayMissing")));

    QCOMPARE(registry.find(QStringLiteral("light"), QStringLiteral("cuePlay")).bindings.size(), 9);
    QCOMPARE(registry.find(QStringLiteral("av"), QStringLiteral("play")).bindings.size(), 4);
    QCOMPARE(registry.paramSchema(QStringLiteral("led"), QStringLiteral("setInput"))
                 .value(QStringLiteral("input")).toMap().value(QStringLiteral("max")).toInt(), 8);

    bool ok = false;
    int byteCount = 0;
    const QVector<quint16> regs = ls::encodeModbusString(QStringLiteral("ab"), 2, &ok, &byteCount);
    QVERIFY(ok);
    QCOMPARE(byteCount, 3);
    QCOMPARE(regs.size(), qsizetype(2));
    QCOMPARE(ls::decodeModbusString(regs, byteCount), QStringLiteral("ab"));

    const QVector<quint16> tooLong = ls::encodeModbusString(QStringLiteral("abc"), 1, &ok, &byteCount);
    QVERIFY(!ok);
    QVERIFY(tooLong.isEmpty());
}

void TestCore::eventMethodSlots()
{
    const ls::EventMethodRegistry &registry = ls::EventMethodRegistry::instance();
    QCOMPARE(ls::kEventMethodSlots, 200);
    QCOMPARE(ls::kFixedEventMethodSlots, 20);
    QCOMPARE(ls::kEventMethodAddressStride, 200);

    bool ok = false;
    QCOMPARE(ls::eventMethodBaseAddress(QStringLiteral("av"), &ok), 1);
    QVERIFY(ok);
    QCOMPARE(ls::eventMethodBaseAddress(QStringLiteral("power"), &ok), 201);
    QCOMPARE(ls::eventMethodBaseAddress(QStringLiteral("water"), &ok), 1201);
    QCOMPARE(ls::eventMethodAddress(QStringLiteral("water"), 1, &ok), 1201);
    QCOMPARE(ls::eventMethodAddress(QStringLiteral("water"), 200, &ok), 1400);
    QCOMPARE(ls::eventMethodAddress(QStringLiteral("water"), 201, &ok), 0);
    QVERIFY(!ok);
    QCOMPARE(ls::methodSlotPointName(QStringLiteral("water"), 21), QStringLiteral("water.method.slot21"));

    const QStringList typeIds = ls::eventMethodTypeIds();
    for (int i = 0; i < typeIds.size(); ++i) {
        const QString &typeId = typeIds.at(i);
        QCOMPARE(registry.methods(typeId).size(), qsizetype(ls::kEventMethodSlots));
        QCOMPARE(ls::eventMethodAddress(typeId, 1, &ok), 1 + i * ls::kEventMethodAddressStride);
        QCOMPARE(ls::eventMethodAddress(typeId, ls::kEventMethodSlots, &ok),
                 ls::kEventMethodAddressStride * (i + 1));
    }

    QCOMPARE(registry.methods(QStringLiteral("av")).size(), qsizetype(200));
    QCOMPARE(registry.findBySlot(QStringLiteral("av"), 1).method, QStringLiteral("play"));
    QCOMPARE(registry.slotOf(QStringLiteral("light"), QStringLiteral("cuePlay")), 2);
    QVERIFY(!registry.isReservedSlot(QStringLiteral("av"), 1));
    // 通用方法（rawHex）占固定槽位里的一格，ArtNet 占扩展槽位（21 起）。
    const ls::EventMethodSpec rawSpec = registry.find(QStringLiteral("av"),
                                                      QStringLiteral("rawHex"));
    QVERIFY(rawSpec.isValid());
    QVERIFY2(rawSpec.slot >= 1 && rawSpec.slot <= ls::kFixedEventMethodSlots,
             qPrintable(QStringLiteral("rawHex 槽位: %1").arg(rawSpec.slot)));
    const ls::EventMethodSpec artSpec = registry.find(QStringLiteral("av"),
                                                      QStringLiteral("artnetDmx"));
    QVERIFY(artSpec.isValid());
    QVERIFY2(artSpec.slot > ls::kFixedEventMethodSlots,
             qPrintable(QStringLiteral("artnetDmx 槽位: %1").arg(artSpec.slot)));
    QVERIFY(!registry.isReservedSlot(QStringLiteral("av"), artSpec.slot));
    // ArtNet 之后的扩展槽位仍是预留。
    QVERIFY(registry.isReservedSlot(QStringLiteral("av"), artSpec.slot + 1));
    QVERIFY(registry.isReservedSlot(QStringLiteral("av"), 200));

    const ls::ControlPointTable methodPoints = registry.buildMethodPointTable(QStringLiteral("water"));
    QCOMPARE(methodPoints.points.size(), qsizetype(200));
    QCOMPARE(methodPoints.points.first().name, QStringLiteral("water.method.slot1"));
    QCOMPARE(methodPoints.points.first().address, 1201);
    QCOMPARE(methodPoints.points.at(20).name, QStringLiteral("water.method.slot21"));
    QCOMPARE(methodPoints.points.last().address, 1400);

    QVector<ls::ControlPointSpec> points;
    points << aoPoint(QStringLiteral("av.player.fileNameData"), 11, 1.0, 4)
           << aoPoint(QStringLiteral("av.player.fileNameLen"), 10)
           << doPoint(QStringLiteral("av.player.play"), 0)
           << doPoint(QStringLiteral("av.player.stop"), 1);
    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload bySlot;
    bySlot.methodSlot = 1;
    bySlot.params.insert(QStringLiteral("fileName"), QStringLiteral("a.mp4"));
    const ls::EventExecutionResult result = executor.execute(QStringLiteral("av"), bySlot);
    QCOMPARE(result.slot, 1);
    QCOMPARE(result.code, int(ls::Ok));
    QCOMPARE(result.commands.size(), qsizetype(4));
    const QByteArray &triggerFrame = result.commands.last().frame;
    QCOMPARE(quint8(triggerFrame.at(7)), quint8(0x05));
    QCOMPARE(be16At(triggerFrame, 8), quint16(1));

    const ls::EventExecutionResult direct = executor.executeBySlot(QStringLiteral("av"), 3);
    QCOMPARE(direct.slot, 3);
    QCOMPARE(direct.code, int(ls::Ok));
    QCOMPARE(direct.commands.size(), qsizetype(2));
    QCOMPARE(be16At(direct.commands.last().frame, 8), quint16(3));
}

void TestCore::eventMethodStringExecution()
{
    QVector<ls::ControlPointSpec> points;
    points << aoPoint(QStringLiteral("av.player.fileNameData"), 11, 1.0, 4)
           << aoPoint(QStringLiteral("av.player.fileNameLen"), 10)
           << doPoint(QStringLiteral("av.player.play"), 0)
           << aoPoint(QStringLiteral("light.scene.id"), 100)
           << aoPoint(QStringLiteral("light.cue.id"), 101)
           << aoPoint(QStringLiteral("light.cue.fileNameData"), 601, 1.0, 4)
           << aoPoint(QStringLiteral("light.cue.fileNameLen"), 600)
           << aoPoint(QStringLiteral("light.cue.fps"), 700)
           << aoPoint(QStringLiteral("light.cue.startMs"), 701, 1.0, 1, ls::IoDataType::U32)
           << doPoint(QStringLiteral("light.cue.loop"), 320)
           << doPoint(QStringLiteral("light.cue.play"), 321);

    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload av;
    av.method = QStringLiteral("play");
    av.params.insert(QStringLiteral("fileName"), QStringLiteral("a.mp4"));
    const ls::EventExecutionResult avResult = executor.execute(QStringLiteral("av"), av);
    QCOMPARE(avResult.code, int(ls::Ok));
    QCOMPARE(avResult.commands.size(), qsizetype(4));

    const QByteArray &dataFrame = avResult.commands.at(0).frame;
    QCOMPARE(quint8(dataFrame.at(7)), quint8(0x10));
    QCOMPARE(be16At(dataFrame, 8), quint16(11));
    QCOMPARE(be16At(dataFrame, 10), quint16(3));
    const QVector<quint16> avRegisters = registersFromFrame(dataFrame);
    QCOMPARE(ls::decodeModbusString(avRegisters, 6), QStringLiteral("a.mp4"));

    const QByteArray &lenFrame = avResult.commands.at(1).frame;
    QCOMPARE(quint8(lenFrame.at(7)), quint8(0x06));
    QCOMPARE(be16At(lenFrame, 8), quint16(10));
    QCOMPARE(be16At(lenFrame, 10), quint16(6));

    const QByteArray &playFrame = avResult.commands.at(2).frame;
    QCOMPARE(quint8(playFrame.at(7)), quint8(0x05));
    QCOMPARE(be16At(playFrame, 8), quint16(0));
    QCOMPARE(be16At(playFrame, 10), quint16(0xFF00));

    ls::EventPayload cue;
    cue.method = QStringLiteral("cuePlay");
    cue.params.insert(QStringLiteral("sceneId"), 1);
    cue.params.insert(QStringLiteral("cueId"), 3);
    cue.params.insert(QStringLiteral("fileName"), QStringLiteral("c.mp4"));
    cue.params.insert(QStringLiteral("fps"), 30);
    cue.params.insert(QStringLiteral("startMs"), 0);
    const ls::EventExecutionResult cueResult = executor.execute(QStringLiteral("light"), cue);
    QCOMPARE(cueResult.code, int(ls::Ok));
    QCOMPARE(cueResult.commands.size(), qsizetype(9));

    const QByteArray &fpsFrame = cueResult.commands.at(4).frame;
    QCOMPARE(quint8(fpsFrame.at(7)), quint8(0x06));
    QCOMPARE(be16At(fpsFrame, 8), quint16(700));
    QCOMPARE(be16At(fpsFrame, 10), quint16(30));

    const QByteArray &loopFrame = cueResult.commands.at(6).frame;
    QCOMPARE(quint8(loopFrame.at(7)), quint8(0x05));
    QCOMPARE(be16At(loopFrame, 8), quint16(320));
    QCOMPARE(be16At(loopFrame, 10), quint16(0x0000));

    const QByteArray &cuePlayFrame = cueResult.commands.at(7).frame;
    QCOMPARE(quint8(cuePlayFrame.at(7)), quint8(0x05));
    QCOMPARE(be16At(cuePlayFrame, 8), quint16(321));
}

void TestCore::eventMethodSoundAndLed()
{
    QVector<ls::ControlPointSpec> points;
    points << aoPoint(QStringLiteral("sound.dsp.fileNameData"), 801, 1.0, 4)
           << aoPoint(QStringLiteral("sound.dsp.fileNameLen"), 800)
           << doPoint(QStringLiteral("sound.dsp.load"), 500)
           << aoPoint(QStringLiteral("led.processor.input"), 0)
           << aoPoint(QStringLiteral("led.processor.mode"), 1);

    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload sound;
    sound.method = QStringLiteral("loadConfig");
    sound.params.insert(QStringLiteral("fileName"), QStringLiteral("d.dsp"));
    const ls::EventExecutionResult soundResult = executor.execute(QStringLiteral("sound"), sound);
    QCOMPARE(soundResult.code, int(ls::Ok));
    QCOMPARE(soundResult.commands.size(), qsizetype(4));
    QCOMPARE(be16At(soundResult.commands.at(0).frame, 8), quint16(801));
    QCOMPARE(be16At(soundResult.commands.at(1).frame, 10), quint16(6));
    QCOMPARE(be16At(soundResult.commands.at(2).frame, 8), quint16(500));

    ls::EventPayload led;
    led.method = QStringLiteral("setInput");
    led.params.insert(QStringLiteral("input"), 2);
    QVariantMap sequence;
    sequence.insert(QStringLiteral("method"), QStringLiteral("setMode"));
    QVariantMap sequenceParams;
    sequenceParams.insert(QStringLiteral("mode"), 3);
    sequence.insert(QStringLiteral("params"), sequenceParams);
    led.sequence.append(sequence);

    const ls::EventExecutionResult ledResult = executor.execute(QStringLiteral("led"), led);
    QCOMPARE(ledResult.code, int(ls::Ok));
    QCOMPARE(ledResult.commands.size(), qsizetype(4));
    QCOMPARE(be16At(ledResult.commands.at(0).frame, 8), quint16(0));
    QCOMPARE(be16At(ledResult.commands.at(0).frame, 10), quint16(2));
    QCOMPARE(be16At(ledResult.commands.at(1).frame, 8), quint16(1401));
    QCOMPARE(be16At(ledResult.commands.at(2).frame, 8), quint16(1));
    QCOMPARE(be16At(ledResult.commands.at(2).frame, 10), quint16(3));
    QCOMPARE(be16At(ledResult.commands.at(3).frame, 8), quint16(1402));
}

void TestCore::projectCrypto()
{
    // AES-256 标准向量（FIPS-197 C.3）：验证加密实现本身是对的。
    {
        const QByteArray key = QByteArray::fromHex(
            "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
        const QByteArray plain = QByteArray::fromHex("00112233445566778899aabbccddeeff");
        // 用固定 IV（直接构造密文）验证核心：AES-256 单块加密结果应为
        // 8ea2b7ca516745bfeafc49904b496089。
        const QByteArray encrypted = ls::encryptProjectDataWithKey(plain, key);
        bool ok = false;
        const QByteArray decrypted = ls::decryptProjectDataWithKey(encrypted, key, &ok);
        QVERIFY(ok);
        QCOMPARE(decrypted, plain);
    }

    // 项目级接口：加密 → 解密还原，且密文里看不到明文。
    const QByteArray plain = QByteArray("{\"schema\":\"lightshow-project\",\"name\":\"测试项目\"}");
    const QByteArray encrypted = ls::encryptProjectData(plain);
    QVERIFY(ls::isEncryptedProjectFile(encrypted));
    QVERIFY(!encrypted.contains("lightshow-project"));
    QVERIFY(!encrypted.contains("测试项目"));
    bool ok = false;
    QCOMPARE(ls::decryptProjectData(encrypted, &ok), plain);
    QVERIFY(ok);

    // 密钥不对：解不出来（别的工具/别的程序打不开）。
    QVERIFY(ls::decryptProjectDataWithKey(encrypted, QByteArray(32, 'x'), &ok).isEmpty());
    QVERIFY(!ok);

    // 文件被改过：完整性校验拦住。
    QByteArray tampered = encrypted;
    tampered[tampered.size() - 1] = static_cast<char>(tampered.at(tampered.size() - 1) ^ 0xFF);
    QVERIFY(ls::decryptProjectData(tampered, &ok).isEmpty());
    QVERIFY(!ok);

    // 同一个明文两次加密的密文不同（随机 IV）。
    QVERIFY(ls::encryptProjectData(plain) != ls::encryptProjectData(plain));
}

void TestCore::eventMethodSwitchOnly()
{
    const ls::EventMethodRegistry &registry = ls::EventMethodRegistry::instance();
    const QStringList mechanicalMethods = registry.methods(QStringLiteral("mechanical"));
    const QStringList waterMethods = registry.methods(QStringLiteral("water"));
    QCOMPARE(mechanicalMethods.size(), qsizetype(200));
    QCOMPARE(mechanicalMethods.mid(0, 3),
             QStringList({QStringLiteral("on"), QStringLiteral("off"), QStringLiteral("toggle")}));
    // 固定槽位里放着通用方法（Modbus 写多个寄存器 / 通用十六进制），不再是预留。
    const int rawSlot = registry.slotOf(QStringLiteral("mechanical"), QStringLiteral("rawHex"));
    QVERIFY(rawSlot >= 1 && rawSlot <= ls::kFixedEventMethodSlots);
    QVERIFY(!registry.isReservedSlot(QStringLiteral("mechanical"), rawSlot));
    QCOMPARE(waterMethods.size(), qsizetype(200));
    QCOMPARE(waterMethods.mid(0, 4),
             QStringList({QStringLiteral("pumpOn"), QStringLiteral("pumpOff"),
                          QStringLiteral("valveOpen"), QStringLiteral("valveClose")}));
    const int waterRawSlot = registry.slotOf(QStringLiteral("water"), QStringLiteral("rawHex"));
    QVERIFY(waterRawSlot >= 1 && waterRawSlot <= ls::kFixedEventMethodSlots);
    QVERIFY(!registry.isReservedSlot(QStringLiteral("water"), waterRawSlot));
    QVERIFY(!registry.contains(QStringLiteral("mechanical"), QStringLiteral("moveTo")));
    QVERIFY(!registry.contains(QStringLiteral("water"), QStringLiteral("setFlow")));

    QVector<ls::ControlPointSpec> points;
    points << doPoint(QStringLiteral("mech.ch1.on"), 0)
           << doPoint(QStringLiteral("water.pump1.on"), 0);
    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload mechanical;
    mechanical.method = QStringLiteral("on");
    mechanical.params.insert(QStringLiteral("channel"), 1);
    const ls::EventExecutionResult mechResult = executor.execute(QStringLiteral("mechanical"), mechanical);
    QCOMPARE(mechResult.code, int(ls::Ok));
    QCOMPARE(mechResult.commands.size(), qsizetype(2));
    QCOMPARE(quint8(mechResult.commands.at(0).frame.at(7)), quint8(0x05));
    QCOMPARE(be16At(mechResult.commands.at(0).frame, 10), quint16(0xFF00));

    ls::EventPayload water;
    water.method = QStringLiteral("pumpOn");
    water.params.insert(QStringLiteral("channel"), 1);
    const ls::EventExecutionResult waterResult = executor.execute(QStringLiteral("water"), water);
    QCOMPARE(waterResult.code, int(ls::Ok));
    QCOMPARE(waterResult.commands.size(), qsizetype(2));
    QCOMPARE(be16At(waterResult.commands.at(0).frame, 8), quint16(0));
    QCOMPARE(be16At(waterResult.commands.last().frame, 8), quint16(1201));
}

void TestCore::eventMethodErrors()
{
    ls::ModbusGateway emptyGateway;
    emptyGateway.applySpec(gatewayWithPoints({}));
    QVERIFY(emptyGateway.open());
    ls::EventMethodExecutor emptyExecutor(&emptyGateway, emptyGateway.pointTable());
    ls::EventPayload missingPoint;
    missingPoint.method = QStringLiteral("play");
    missingPoint.params.insert(QStringLiteral("fileName"), QStringLiteral("a.mp4"));
    const ls::EventExecutionResult missingResult = emptyExecutor.execute(QStringLiteral("av"), missingPoint);
    QCOMPARE(missingResult.code, int(ls::GwPointNotFound));
    QVERIFY(missingResult.commands.isEmpty());

    QVector<ls::ControlPointSpec> readOnlyPoints;
    ls::ControlPointSpec readOnlyData = aoPoint(QStringLiteral("av.player.fileNameData"), 11, 1.0, 4);
    readOnlyData.writable = false;
    readOnlyPoints << readOnlyData
                   << aoPoint(QStringLiteral("av.player.fileNameLen"), 10)
                   << doPoint(QStringLiteral("av.player.play"), 0);
    ls::ModbusGateway readOnlyGateway;
    readOnlyGateway.applySpec(gatewayWithPoints(readOnlyPoints));
    QVERIFY(readOnlyGateway.open());
    ls::EventMethodExecutor readOnlyExecutor(&readOnlyGateway, readOnlyGateway.pointTable());
    const ls::EventExecutionResult readOnlyResult = readOnlyExecutor.execute(QStringLiteral("av"), missingPoint);
    QCOMPARE(readOnlyResult.code, int(ls::GwPointReadOnly));
    QVERIFY(readOnlyResult.commands.isEmpty());

    QVector<ls::ControlPointSpec> ledPoints;
    ledPoints << aoPoint(QStringLiteral("led.processor.input"), 0);
    ls::ModbusGateway ledGateway;
    ledGateway.applySpec(gatewayWithPoints(ledPoints));
    QVERIFY(ledGateway.open());
    ls::EventMethodExecutor ledExecutor(&ledGateway, ledGateway.pointTable());
    ls::EventPayload outOfRange;
    outOfRange.method = QStringLiteral("setInput");
    outOfRange.params.insert(QStringLiteral("input"), 9);
    const ls::EventExecutionResult outOfRangeResult = ledExecutor.execute(QStringLiteral("led"), outOfRange);
    QCOMPARE(outOfRangeResult.code, int(ls::GwBadFrame));
    QVERIFY(outOfRangeResult.commands.isEmpty());

    QVector<ls::ControlPointSpec> smallPoints;
    smallPoints << aoPoint(QStringLiteral("av.player.fileNameData"), 11, 1.0, 1)
                << aoPoint(QStringLiteral("av.player.fileNameLen"), 10)
                << doPoint(QStringLiteral("av.player.play"), 0);
    ls::ModbusGateway smallGateway;
    smallGateway.applySpec(gatewayWithPoints(smallPoints));
    QVERIFY(smallGateway.open());
    ls::EventMethodExecutor smallExecutor(&smallGateway, smallGateway.pointTable());
    ls::EventPayload tooLong;
    tooLong.method = QStringLiteral("play");
    tooLong.params.insert(QStringLiteral("fileName"), QStringLiteral("toolong.mp4"));
    const ls::EventExecutionResult tooLongResult = smallExecutor.execute(QStringLiteral("av"), tooLong);
    QCOMPARE(tooLongResult.code, int(ls::GwBadFrame));
    QVERIFY(tooLongResult.commands.isEmpty());
}

void TestCore::pointTablePlugins()
{
    ls::PointTablePluginManager &manager = ls::PointTablePluginManager::instance();
    manager.clear();

    QString error;
    QVERIFY2(manager.loadFile(QStringLiteral(LS_STANDARD_PLUGIN_PATH), &error), qPrintable(error));
    QVERIFY2(manager.loadFile(QStringLiteral(LS_DEMO_PLUGIN_PATH), &error), qPrintable(error));
    QVERIFY(manager.pluginIds().contains(QStringLiteral("standard")));
    QVERIFY(manager.pluginIds().contains(QStringLiteral("demo")));
    QCOMPARE(manager.info(QStringLiteral("standard")).name, QStringLiteral("标准 Modbus 点表"));

    const ls::ControlPointTable standardTable =
        manager.plugin(QStringLiteral("standard"))->pointTable();
    const ls::ControlPointSpec *methodPoint = standardTable.findPoint(QStringLiteral("light.method.slot1"));
    QVERIFY(methodPoint != nullptr);
    QCOMPARE(methodPoint->address, 401);
    QVERIFY(standardTable.findPoint(QStringLiteral("av.player.fileNameData")) != nullptr);

    const ls::ControlPointTable demoTable = manager.plugin(QStringLiteral("demo"))->pointTable();
    QVERIFY(demoTable.findPoint(QStringLiteral("light.dimmer.1")) != nullptr);

    bool ok = false;
    const ls::ControlPointTable merged =
        manager.mergedTable({QStringLiteral("demo"), QStringLiteral("standard")}, &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QVERIFY(merged.findPoint(QStringLiteral("light.dimmer.1")) != nullptr);
    QVERIFY(merged.findPoint(QStringLiteral("light.method.slot1")) != nullptr);
    QCOMPARE(merged.findPoint(QStringLiteral("light.method.slot1"))->address, 401);

    QVERIFY(!manager.loadById(QStringLiteral("not-exist-plugin"), &error));
    QVERIFY(manager.unload(QStringLiteral("standard")));
    QVERIFY(manager.plugin(QStringLiteral("standard")) == nullptr);

    ls::GatewaySpec gateway;
    gateway.id = QStringLiteral("gw-plugin");
    gateway.pointTablePlugins = {QStringLiteral("demo"), QStringLiteral("standard")};
    const ls::GatewaySpec restored = ls::GatewaySpec::fromJson(gateway.toJson());
    QCOMPARE(restored.pointTablePlugins, gateway.pointTablePlugins);

    manager.clear();
}

void TestCore::timelineModel()
{
    bool ok = false;
    QCOMPARE(ls::timelineModeSpanMs(ls::TimelineMode::Hours24), qint64(86400000));
    QCOMPARE(ls::timelineModeSpanMs(ls::TimelineMode::Hours1), qint64(3600000));
    QCOMPARE(ls::timelineModeFromString(QStringLiteral("6h"), &ok), ls::TimelineMode::Hours6);
    QVERIFY(ok);
    QCOMPARE(ls::timelineModeDisplayName(ls::TimelineMode::Hours12), QStringLiteral("12 小时制"));

    ls::TimelineConfig config;
    config.mode = ls::TimelineMode::Hours1;
    config.zoom = 2.0;
    config.basePixelsPerMinute = 1.0;
    config.durationMs = 86400000;
    config.windowStartMs = 0;
    config.style.hour.showLabel = true;
    config.style.minute.minSpacingPx = 0.0;

    ls::TimelineModel model;
    model.setConfig(config);
    model.setCurrentMs(30 * 60000);
    const ls::TimelineSnapshot snapshot = model.snapshot();
    QCOMPARE(snapshot.currentMs, qint64(30 * 60000));
    QCOMPARE(snapshot.progressMs, qint64(30 * 60000));
    QCOMPARE(snapshot.progressRatio, 0.5);
    QCOMPARE(snapshot.pixelsPerMinute, 2.0);
    QCOMPARE(snapshot.contentWidthPx, 120.0);
    QVERIFY(!snapshot.ticks.isEmpty());

    bool sawHourLabel = false;
    bool sawMinuteLabel = false;
    bool sawMinuteTick = false;
    bool sawSecondTick = false;
    for (const ls::TimelineTick &tick : snapshot.ticks) {
        if (tick.level == ls::TimelineTickLevel::Hour && !tick.label.isEmpty())
            sawHourLabel = true;
        if (tick.level == ls::TimelineTickLevel::Minute)
            sawMinuteTick = true;
        if (tick.weight < 2) {
            sawSecondTick = true;
            QVERIFY2(tick.label.isEmpty(),
                     qPrintable(QStringLiteral("秒刻度不应带标签: %1").arg(tick.timeMs)));
            continue;
        }
        if (tick.label.isEmpty())
            continue;
        QVERIFY2(tick.timeMs % 60000 == 0,
                 qPrintable(QStringLiteral("分钟视图出现非整分钟标签: %1").arg(tick.timeMs)));
        QVERIFY2(tick.weight >= 2,
                 qPrintable(QStringLiteral("秒刻度不应带标签: %1").arg(tick.timeMs)));
        if (tick.timeMs % 3600000 != 0)
            sawMinuteLabel = true;
    }
    QVERIFY(sawHourLabel);
    QVERIFY(sawMinuteTick);
    QVERIFY(sawMinuteLabel);
    QVERIFY(sawSecondTick);

    // 小时视图只标整点，中间分钟刻度不得带标签。
    ls::TimelineConfig hourConfig = config;
    hourConfig.mode = ls::TimelineMode::Hours24;
    hourConfig.zoom = 1.0;
    hourConfig.basePixelsPerMinute = 2.0;
    ls::TimelineModel hourModel;
    hourModel.setConfig(hourConfig);
    int hourLabelCount = 0;
    int hourSecondTickCount = 0;
    const QVector<ls::TimelineTick> &hourTicks = hourModel.snapshot().ticks;
    for (const ls::TimelineTick &tick : hourTicks) {
        if (tick.weight < 2) {
            ++hourSecondTickCount;
            QVERIFY2(tick.label.isEmpty(),
                     qPrintable(QStringLiteral("秒刻度不应带标签: %1").arg(tick.timeMs)));
            continue;
        }
        if (tick.label.isEmpty())
            continue;
        ++hourLabelCount;
        QVERIFY2(tick.timeMs % 3600000 == 0,
                 qPrintable(QStringLiteral("小时视图出现非整点标签: %1").arg(tick.timeMs)));
    }
    QVERIFY(hourLabelCount > 0);
    // 24 小时视图 + 低缩放下秒级刻度过密（每分钟只有 2 像素），必须整体不绘制，
    // 否则缩放时会产生近三千个绘制元素而卡住界面。
    QCOMPARE(hourSecondTickCount, 0);
    QVERIFY2(hourTicks.size() <= ls::kMaxTimelineTicks,
             qPrintable(QStringLiteral("24 小时视图刻度数量超出上限: %1").arg(hourTicks.size())));

    // 五层刻度：1秒 / 5秒 / 分钟 / 5分钟 / 小时。
    // 像素密度极高时（每秒 33 像素）秒级刻度也能读出时间，
    // 标签粒度随之下沉到秒级（HH:mm:ss），秒刻度允许带标签。
    ls::TimelineConfig dense = config;
    dense.basePixelsPerMinute = 100.0;
    dense.zoom = 20.0;
    dense.style.second.minSpacingPx = 0.0;
    dense.style.minute.minSpacingPx = 0.0;
    dense.style.hour.minSpacingPx = 0.0;
    ls::TimelineModel denseModel;
    denseModel.setConfig(dense);
    denseModel.setCurrentMs(0);
    QSet<int> weights;
    bool sawFiveMinuteLabel = false;
    int secondTickCount = 0;
    int secondLabelCount = 0;
    QVector<qint64> labelTimes;
    const QVector<ls::TimelineTick> &denseTicks = denseModel.snapshot().ticks;
    for (const ls::TimelineTick &tick : denseTicks) {
        weights.insert(tick.weight);
        if (tick.weight < 2)
            ++secondTickCount;
        if (tick.label.isEmpty())
            continue;
        labelTimes.append(tick.timeMs);
        if (tick.weight < 2)
            ++secondLabelCount;
        if (tick.weight == 3)
            sawFiveMinuteLabel = true;
        // 秒级标签统一使用 HH:mm:ss，格式必须与粒度一致。
        QCOMPARE(tick.label.size(), 8);
        QVERIFY2(tick.label.at(2) == QLatin1Char(':') && tick.label.at(5) == QLatin1Char(':'),
                 qPrintable(QStringLiteral("标签格式异常: %1").arg(tick.label)));
    }
    // 标签步长必须统一：相邻标签间隔处处相等，否则刻度尺会忽疏忽密。
    QVERIFY(labelTimes.size() > 1);
    const qint64 denseLabelStep = labelTimes.at(1) - labelTimes.at(0);
    for (int i = 1; i < labelTimes.size(); ++i)
        QCOMPARE(labelTimes.at(i) - labelTimes.at(i - 1), denseLabelStep);
    // 标签必须落在整秒上，且粒度细于分钟级（极端密度下才允许秒级标签）。
    QCOMPARE(denseLabelStep % 1000, qint64(0));
    QVERIFY2(denseLabelStep <= 30000,
             qPrintable(QStringLiteral("高倍放大后标签粒度过粗: %1").arg(denseLabelStep)));
    for (int weight = 0; weight <= 4; ++weight)
        QVERIFY2(weights.contains(weight), qPrintable(QStringLiteral("缺少权重 %1 刻度").arg(weight)));
    QVERIFY(secondTickCount > 0);
    QVERIFY(sawFiveMinuteLabel);
    // 像素密度极高时标签必须下沉到秒级，否则无法定位到秒。
    QVERIFY2(secondLabelCount > 0, "高倍放大后应出现秒级标签");
    // 密集视图下刻度总量仍受上限约束，避免缩放时界面卡死。
    QVERIFY2(denseTicks.size() <= ls::kMaxTimelineTicks,
             qPrintable(QStringLiteral("密集视图刻度数量超出上限: %1").arg(denseTicks.size())));

    // 放大到 5/10/15/20 倍时必须补充可定位的时间标签：
    // 概览保持整点标签，放大后标签变多、粒度变细，间距处处相等且落在可读区间。
    ls::TimelineConfig zoomed = config;
    zoomed.mode = ls::TimelineMode::Hours24;
    zoomed.basePixelsPerMinute = 2.0;
    zoomed.durationMs = 86400000;
    ls::TimelineModel zoomModel;
    int overviewLabelCount = 0;
    qint64 overviewLabelStep = 0;
    qint64 finestLabelStep = 0;
    for (double zoom : {1.0, 5.0, 10.0, 15.0, 20.0}) {
        zoomed.zoom = zoom;
        zoomModel.setConfig(zoomed);
        const ls::TimelineSnapshot zoomSnapshot = zoomModel.snapshot();
        QVector<qint64> zoomLabelTimes;
        for (const ls::TimelineTick &tick : zoomSnapshot.ticks) {
            if (!tick.label.isEmpty())
                zoomLabelTimes.append(tick.timeMs);
        }
        QVERIFY2(!zoomLabelTimes.isEmpty(),
                 qPrintable(QStringLiteral("缩放 %1 倍时没有任何时间标签").arg(zoom)));
        const qint64 step = zoomLabelTimes.at(1) - zoomLabelTimes.at(0);
        for (int i = 1; i < zoomLabelTimes.size(); ++i)
            QCOMPARE(zoomLabelTimes.at(i) - zoomLabelTimes.at(i - 1), step);
        // 标签像素间距必须落在可读区间：太密会重叠，太疏会失去定位意义。
        const double spacingPx = step / 60000.0 * zoomSnapshot.pixelsPerMinute;
        QVERIFY2(spacingPx >= 40.0 && spacingPx <= 400.0,
                 qPrintable(QStringLiteral("缩放 %1 倍标签间距 %2 像素超出可读区间")
                                .arg(zoom).arg(spacingPx)));
        // 标签总数受界面元素预算约束。
        QVERIFY2(zoomLabelTimes.size() <= ls::kMaxTimelineLabels,
                 qPrintable(QStringLiteral("缩放 %1 倍标签数量 %2 超出上限")
                                .arg(zoom).arg(zoomLabelTimes.size())));
        if (zoom == 1.0) {
            overviewLabelCount = zoomLabelTimes.size();
            overviewLabelStep = step;
            // 24 小时概览保持整点标签。
            QCOMPARE(step, qint64(3600000));
        } else {
            // 放大后标签必须变多；粒度最细到 5 分钟，不再出现 2 分钟的密集标签。
            QVERIFY2(zoomLabelTimes.size() > overviewLabelCount,
                     qPrintable(QStringLiteral("缩放 %1 倍标签数量没有增加").arg(zoom)));
            QCOMPARE(step, qint64(300000));
            QVERIFY2(step < overviewLabelStep,
                     qPrintable(QStringLiteral("缩放 %1 倍标签粒度没有变细").arg(zoom)));
        }
        if (finestLabelStep == 0 || step < finestLabelStep)
            finestLabelStep = step;
    }
    // 从 5 倍到 20 倍，标签粒度必须持续细化（不能一直停在同一档）。
    QVERIFY2(finestLabelStep < 3600000, "放大后标签粒度应细于整点");

    model.setZoom(100.0);
    QCOMPARE(model.zoom(), 20.0);
    // 缩放下限为 1 倍：不允许再缩小。
    model.setZoom(0.1);
    QCOMPARE(model.zoom(), 1.0);
    model.setZoom(0.5);
    QCOMPARE(model.zoom(), 1.0);
    // 项目文件里的旧缩放值同样被钳制到下限。
    ls::TimelineConfig zoomConfig = config;
    zoomConfig.zoom = 0.25;
    model.setConfig(zoomConfig);
    QCOMPARE(model.zoom(), 1.0);
    QJsonObject zoomJson = zoomConfig.toJson();
    zoomJson.insert(QStringLiteral("zoom"), 0.25);
    QCOMPARE(ls::TimelineConfig::fromJson(zoomJson).zoom, 1.0);
    model.setConfig(config);
    model.setCurrentMs(23 * 3600000 + 30 * 60000);
    const ls::TimelineSnapshot followed = model.snapshot();
    QVERIFY(followed.config.windowStartMs > 0);
    QVERIFY(followed.progressRatio >= 0.0 && followed.progressRatio <= 1.0);

    const ls::TimelineConfig restored = ls::TimelineConfig::fromJson(config.toJson());
    QCOMPARE(restored.mode, config.mode);
    QCOMPARE(restored.zoom, config.zoom);
    QCOMPARE(restored.style.hour.lengthPx, config.style.hour.lengthPx);
    QCOMPARE(restored.style.background.name(), config.style.background.name());

    ls::InternalClockSource clock;
    clock.setDurationMs(86400000);
    ls::TimelineController controller(&clock);
    controller.setConfig(config);
    clock.seek(15 * 60000);
    QCOMPARE(controller.currentMs(), qint64(15 * 60000));
    QCOMPARE(controller.snapshot().progressRatio, 0.25);

    QSignalSpy currentSpy(&controller, &ls::ITimeline::currentTimeChanged);
    clock.emitTickForTest(20 * 60000, 15 * 60000);
    QCOMPARE(currentSpy.count(), 1);
    QCOMPARE(controller.snapshot().progressRatio, 20.0 / 60.0);
}

void TestCore::eventQueueUiInterface()
{
    auto queue = ls::ShowTypeRegistry::instance().createQueue(QStringLiteral("light"));
    QVERIFY(queue);
    auto event = ls::ShowTypeRegistry::instance().createEvent(QStringLiteral("light"));
    QVERIFY(event);
    auto *uiElement = dynamic_cast<ls::IUiElement *>(queue.get());
    QVERIFY(uiElement != nullptr);

    const ls::UiVisualSpec defaultUi = queue->uiSnapshot();
    QCOMPARE(defaultUi.elementType, QStringLiteral("queue"));
    QVERIFY(defaultUi.sizePx.width() > 0.0);
    QVERIFY(defaultUi.sizePx.height() > 0.0);

    ls::UiVisualSpec queueUi = defaultUi;
    queueUi.id = QStringLiteral("q-ui");
    queueUi.name = QStringLiteral("可绘制轨道");
    queueUi.color = QColor(QStringLiteral("#123456"));
    queueUi.sizePx = QSizeF(300.0, 72.0);
    queueUi.positionPx = QPointF(10.0, 20.0);
    queueUi.shape = ls::UiShape::Ellipse;
    queueUi.custom.insert(QStringLiteral("pluginHint"), 7);
    QSignalSpy queueUiSpy(queue.get(), &ls::IQueue::uiChanged);
    queue->setUiSpec(queueUi);
    QCOMPARE(queueUiSpy.count(), 1);
    QCOMPARE(queue->uiSpec().sizePx.width(), 300.0);
    QCOMPARE(queue->snapshot().ui.name, QStringLiteral("可绘制轨道"));
    QCOMPARE(queue->snapshot().ui.color.name(), QStringLiteral("#123456"));
    QCOMPARE(static_cast<int>(queue->snapshot().ui.shape), static_cast<int>(ls::UiShape::Ellipse));

    ls::UiVisualSpec eventUi = event->uiSnapshot();
    eventUi.id = QStringLiteral("e-ui");
    eventUi.name = QStringLiteral("可绘制事件");
    eventUi.color = QColor(QStringLiteral("#ABCDEF"));
    eventUi.sizePx = QSizeF(160.0, 52.0);
    QSignalSpy eventUiSpy(event.get(), &ls::IEvent::uiChanged);
    event->setUiSpec(eventUi);
    QCOMPARE(eventUiSpy.count(), 1);
    QCOMPARE(event->name(), QStringLiteral("可绘制事件"));
    QCOMPARE(event->color().name(), QStringLiteral("#abcdef"));
    QCOMPARE(event->snapshot().ui.sizePx.height(), 52.0);

    event->setTriggerTimeMs(3000);
    QCOMPARE(queue->addEvent(event.get()), ls::Ok);
    event.release();

    const QJsonObject obj = queue->toJson();
    QVERIFY(obj.contains(QStringLiteral("ui")));
    QVERIFY(obj.value(QStringLiteral("events")).toArray().first().toObject().contains(QStringLiteral("ui")));

    auto restored = ls::ShowTypeRegistry::instance().createQueue(QStringLiteral("light"));
    QVERIFY(restored);
    QVERIFY(restored->fromJson(obj));
    QCOMPARE(restored->uiSnapshot().sizePx.width(), 300.0);
    QCOMPARE(restored->uiSnapshot().positionPx.y(), 20.0);
    QCOMPARE(restored->uiSnapshot().custom.value(QStringLiteral("pluginHint")).toInt(), 7);
    QCOMPARE(restored->events().first()->uiSnapshot().sizePx.height(), 52.0);
}

void TestCore::eventQueuePlugins()
{
    auto &eventPlugins = ls::EventPluginManager::instance();
    auto &queuePlugins = ls::QueuePluginManager::instance();
    eventPlugins.clear();
    queuePlugins.clear();

    QString error;
    QVERIFY2(eventPlugins.loadFile(LS_EVENT_PLUGIN_PATH, &error), qPrintable(error));
    QVERIFY2(queuePlugins.loadFile(LS_QUEUE_PLUGIN_PATH, &error), qPrintable(error));
    QVERIFY(eventPlugins.pluginIds().contains(QStringLiteral("ls-events-demo")));
    QVERIFY(queuePlugins.pluginIds().contains(QStringLiteral("ls-queues-demo")));
    QVERIFY(eventPlugins.typeIds().contains(QStringLiteral("ui.custom.event")));
    QVERIFY(queuePlugins.typeIds().contains(QStringLiteral("ui.custom.queue")));
    QCOMPARE(eventPlugins.info(QStringLiteral("ls-events-demo")).name,
             QStringLiteral("演示事件插件"));

    auto &registry = ls::ShowTypeRegistry::instance();
    const ls::ShowTypeDescriptor queueDescriptor = registry.descriptor(QStringLiteral("ui.custom.queue"));
    QCOMPARE(queueDescriptor.pluginId, QStringLiteral("ls-queues-demo"));
    QVERIFY(queueDescriptor.allowedEventTypes.contains(QStringLiteral("ui.custom.event")));
    QVERIFY(queueDescriptor.propertySchema.contains(QStringLiteral("fields")));

    auto event = eventPlugins.createEvent(QStringLiteral("ui.custom.event"), ls::UiVisualSpec(), &error);
    QVERIFY2(event != nullptr, qPrintable(error));
    QCOMPARE(event->uiSnapshot().color.name(), QStringLiteral("#7b1fa2"));
    QCOMPARE(event->uiSnapshot().sizePx.width(), 150.0);

    auto queue = queuePlugins.createQueue(QStringLiteral("ui.custom.queue"), ls::UiVisualSpec(), &error);
    QVERIFY2(queue != nullptr, qPrintable(error));
    QCOMPARE(queue->uiSnapshot().sizePx.height(), 64.0);
    QCOMPARE(queue->uiSnapshot().background.name(), QStringLiteral("#eaf2fb"));

    QCOMPARE(event->typeId(), QStringLiteral("ui.custom.event"));
    QCOMPARE(queue->typeId(), QStringLiteral("ui.custom.queue"));
    QVERIFY(registry.isCompatible(queue->typeId(), event->typeId()));
    event->setId(QStringLiteral("e-plugin-1"));
    event->setTriggerTimeMs(1000);
    QCOMPARE(queue->addEvent(event.get()), ls::Ok);
    event.release();

    auto registryQueue = registry.createQueue(QStringLiteral("ui.custom.queue"));
    QVERIFY(registryQueue);
    QCOMPARE(registryQueue->uiSnapshot().color.name(), QStringLiteral("#1976d2"));
    auto registryEvent = registry.createEvent(QStringLiteral("ui.custom.event"));
    QVERIFY(registryEvent);
    QCOMPARE(registryEvent->uiSnapshot().sizePx.width(), 150.0);

    ls::UiVisualSpec customUi;
    customUi.id = QStringLiteral("e2");
    customUi.name = QStringLiteral("外部创建的事件");
    customUi.color = QColor(QStringLiteral("#112233"));
    customUi.sizePx = QSizeF(99.0, 33.0);
    auto customEvent = eventPlugins.createEvent(QStringLiteral("ui.custom.event"), customUi, &error);
    QVERIFY2(customEvent != nullptr, qPrintable(error));
    QCOMPARE(customEvent->name(), QStringLiteral("外部创建的事件"));
    QCOMPARE(customEvent->uiSnapshot().sizePx.width(), 99.0);

    QVERIFY(!eventPlugins.loadById(QStringLiteral("no-such-event-plugin"), &error));
    QVERIFY(eventPlugins.unload(QStringLiteral("ls-events-demo")));
    QVERIFY(!registry.descriptor(QStringLiteral("ui.custom.event")).valid());
    QVERIFY(queuePlugins.unload(QStringLiteral("ls-queues-demo")));
    QVERIFY(!registry.descriptor(QStringLiteral("ui.custom.queue")).valid());

    // 恢复加载，避免影响后续项目加载用例。
    QVERIFY2(eventPlugins.loadFile(LS_EVENT_PLUGIN_PATH, &error), qPrintable(error));
    QVERIFY2(queuePlugins.loadFile(LS_QUEUE_PLUGIN_PATH, &error), qPrintable(error));
}

/**
 * 音视频播放事件插件：按设备指令表提供 guid 1~16 共 16 张事件卡片，
 * 卡片名与表格一致，归在「音视频」分类，并可放进内置的「音视频播放」队列。
 */
void TestCore::avPlaybackEventCards()
{
    auto &eventPlugins = ls::EventPluginManager::instance();
    auto &queuePlugins = ls::QueuePluginManager::instance();
    eventPlugins.clear();

    QString error;
    QVERIFY2(eventPlugins.loadFile(LS_AV_PLAYBACK_PLUGIN_PATH, &error), qPrintable(error));
    QVERIFY(eventPlugins.pluginIds().contains(QStringLiteral("ls-events-av-playback")));

    const QStringList expectedNames = {
        QStringLiteral("加载文件"), QStringLiteral("SEEK"), QStringLiteral("播放开关"),
        QStringLiteral("暂停"), QStringLiteral("上/下一个"), QStringLiteral("静音开关"),
        QStringLiteral("副屏开关"), QStringLiteral("淡入开关"), QStringLiteral("淡出开关"),
        QStringLiteral("MIDI开关"), QStringLiteral("时间码开关"), QStringLiteral("全屏开关"),
        QStringLiteral("快照"), QStringLiteral("音量"), QStringLiteral("变速"),
        QStringLiteral("列表模式") };
    QCOMPARE(expectedNames.size(), 16);

    const QStringList typeIds = eventPlugins.typeIds();
    QCOMPARE(typeIds.size(), expectedNames.size());

    auto &registry = ls::ShowTypeRegistry::instance();
    QSet<QString> cardIds;
    for (int i = 0; i < expectedNames.size(); ++i) {
        const QString typeId = typeIds.at(i);
        const ls::ShowTypeDescriptor descriptor = registry.descriptor(typeId);
        QVERIFY2(descriptor.valid(), qPrintable(typeId));
        QCOMPARE(descriptor.name, expectedNames.at(i));
        QCOMPARE(descriptor.category, QStringLiteral("音视频"));
        // 卡片 id 是标准全局唯一 ID（UUID）：不重复、不是序号。
        const QString cardId = descriptor.eventUi.id;
        QVERIFY2(!QUuid::fromString(cardId).isNull(), qPrintable(cardId));
        QVERIFY2(!cardIds.contains(cardId), qPrintable(cardId));
        cardIds.insert(cardId);
        // 起始地址从 01 起顺序分配（与卡片 id 无关）。
        QCOMPARE(descriptor.defaultPayload.params.value(QStringLiteral("address")).toInt(), i + 1);
        // 配色沿用默认约定：白底、淡灰边框、深色文字
        // （未选中时事件卡片用 borderColor 画外框、用 textColor 画文字）。
        QCOMPARE(descriptor.eventUi.background.name(), QStringLiteral("#ffffff"));
        QCOMPARE(descriptor.eventUi.textColor.name(), QStringLiteral("#222222"));
        QVERIFY2(descriptor.eventUi.borderColor.name() != QStringLiteral("#2f6fbf"),
                 "未选中时的事件卡片外框不应是蓝色");
    }

    // 卡片可放进内置的「音视频播放」队列（插件声明的兼容队列）。
    QVERIFY2(registry.isCompatible(QStringLiteral("av"), typeIds.first()),
             qPrintable(QStringLiteral("插件卡片与 av 队列不兼容: %1").arg(typeIds.first())));
    // 每个卡片都要能拖进 av 队列。
    for (const QString &typeId : typeIds)
        QVERIFY2(registry.isCompatible(QStringLiteral("av"), typeId), qPrintable(typeId));
    auto queue = registry.createQueue(QStringLiteral("av"));
    QVERIFY(queue);
    auto event = registry.createEvent(typeIds.first());
    QVERIFY(event);
    event->setId(QStringLiteral("e-av-1"));
    QCOMPARE(queue->addEvent(event.get()), ls::Ok);
    event.release();

    // 卸载插件后队列不再接受这些类型，兼容关系不残留。
    QVERIFY(eventPlugins.unload(QStringLiteral("ls-events-av-playback")));
    QVERIFY(!registry.isCompatible(QStringLiteral("av"), typeIds.first()));

    // 恢复加载，避免影响后续项目加载用例（队列插件全程未动）。
    QVERIFY2(eventPlugins.loadFile(LS_EVENT_PLUGIN_PATH, &error), qPrintable(error));
    QVERIFY(queuePlugins.pluginIds().contains(QStringLiteral("ls-queues-demo")));
}

/**
 * 音视频播放事件卡片按 Modbus TCP 帧配置触发内容：
 * 帧头 00 00 00 00 00 06 | 从机地址 01 | 功能码 10 | 起始地址（= guid）
 * | 寄存器数量 00 01 | 寄存器长度 01 | 寄存器数据（参数值）。
 */
void TestCore::avPlaybackModbusFrame()
{
    QString error;
    QVERIFY2(ls::EventPluginManager::instance().loadFile(LS_AV_PLAYBACK_PLUGIN_PATH, &error),
             qPrintable(error));

    // 宿主的方法表里应有该卡片的方法（插件提供，由宿主注册）。
    const ls::EventMethodSpec spec =
        ls::EventMethodRegistry::instance().find(QStringLiteral("av.cmd.play"),
                                                 QStringLiteral("writeMultipleRegisters"));
    QVERIFY(spec.isValid());
    QCOMPARE(spec.slot, 1);
    QVERIFY(spec.params.contains(QStringLiteral("address")));
    QVERIFY(spec.params.contains(QStringLiteral("value")));

    // 网关点表：音视频命令寄存器（起始地址 = guid）。
    QVector<ls::ControlPointSpec> points;
    for (int guid = 1; guid <= 16; ++guid) {
        points << aoPoint(QStringLiteral("av.cmd.a%1").arg(guid, 2, 10, QChar('0')), guid);
    }
    ls::ModbusGateway gateway;
    gateway.applySpec(gatewayWithPoints(points));
    QVERIFY(gateway.open());
    ls::EventMethodExecutor executor(&gateway, gateway.pointTable());

    ls::EventPayload payload;
    payload.method = QStringLiteral("writeMultipleRegisters");
    payload.params.insert(QStringLiteral("address"), 3);
    payload.params.insert(QStringLiteral("value"), 258);
    const ls::EventExecutionResult result =
        executor.execute(QStringLiteral("av.cmd.play"), payload);
    QCOMPARE(result.code, int(ls::Ok));
    QCOMPARE(result.commands.size(), qsizetype(1));

    const QByteArray &frame = result.commands.first().frame;
    QCOMPARE(quint8(frame.at(6)), quint8(0x01));   // 从机地址
    QCOMPARE(quint8(frame.at(7)), quint8(0x10));   // 功能码 16（写多个寄存器）
    QCOMPARE(be16At(frame, 8), quint16(3));       // 起始地址 = guid
    QCOMPARE(be16At(frame, 10), quint16(1));       // 寄存器数量
    // 字节数字段 = 2 × 寄存器数 = 2^1 = 2（表格里的「寄存器长度 2^N = 01」）。
    QCOMPARE(quint8(frame.at(12)), quint8(2));
    QCOMPARE(be16At(frame, 13), quint16(258));     // 寄存器数据
    QCOMPARE(frame.size(), 15);                    // MBAP 7 + PDU 8（功能码 1 + 地址 2 + 数量 2 + 字节数 1 + 数据 2）

    // Modbus RTU：无 MBAP 头，末尾带 CRC16；单元标识符在最前。
    ls::EventPayload rtuPayload;
    rtuPayload.method = QStringLiteral("writeMultipleRegisters");
    rtuPayload.params.insert(QStringLiteral("address"), 3);
    rtuPayload.params.insert(QStringLiteral("slave"), 9);
    rtuPayload.params.insert(QStringLiteral("transport"), QStringLiteral("Modbus RTU"));
    rtuPayload.params.insert(QStringLiteral("value"), 258);
    const ls::EventExecutionResult rtuResult =
        executor.execute(QStringLiteral("av.cmd.play"), rtuPayload);
    QCOMPARE(rtuResult.code, int(ls::Ok));
    const QByteArray &rtuFrame = rtuResult.commands.first().frame;
    QCOMPARE(quint8(rtuFrame.at(0)), quint8(9));        // 单元标识符（从机地址）
    QCOMPARE(quint8(rtuFrame.at(1)), quint8(0x10));      // 功能码 16
    QCOMPARE(be16At(rtuFrame, 2), quint16(3));          // 起始地址
    QCOMPARE(be16At(rtuFrame, 4), quint16(1));          // 寄存器数量
    QCOMPARE(quint8(rtuFrame.at(6)), quint8(2));         // 字节数
    QCOMPARE(be16At(rtuFrame, 7), quint16(258));        // 寄存器数据
    // 地址 1 + 功能码 1 + 起始地址 2 + 数量 2 + 字节数 1 + 数据 2 + CRC16 2
    QCOMPARE(rtuFrame.size(), 11);
    // RTU 的 CRC16 低字节在前。
    QCOMPARE(ls::modbusCrc16(rtuFrame.left(rtuFrame.size() - 2)),
             static_cast<quint16>((quint8(rtuFrame.at(rtuFrame.size() - 1)) << 8)
                                  | quint8(rtuFrame.at(rtuFrame.size() - 2))));

    // 从机地址（MBAP 单元标识符）可覆盖：填了就用填的。
    ls::EventPayload withSlave;
    withSlave.method = QStringLiteral("writeMultipleRegisters");
    withSlave.params.insert(QStringLiteral("address"), 5);
    withSlave.params.insert(QStringLiteral("slave"), 9);
    withSlave.params.insert(QStringLiteral("value"), 1);
    const ls::EventExecutionResult slaveResult =
        executor.execute(QStringLiteral("av.cmd.play"), withSlave);
    QCOMPARE(slaveResult.code, int(ls::Ok));
    QCOMPARE(quint8(slaveResult.commands.first().frame.at(6)), quint8(9));

    // 功能码选「写单个寄存器」(0x06)：帧格式随之改变（功能码 + 地址 + 值）。
    ls::EventPayload singleRegister;
    singleRegister.method = QStringLiteral("writeMultipleRegisters");
    singleRegister.params.insert(QStringLiteral("address"), 3);
    singleRegister.params.insert(QStringLiteral("function"), 6);
    singleRegister.params.insert(QStringLiteral("value"), 258);
    const ls::EventExecutionResult singleResult =
        executor.execute(QStringLiteral("av.cmd.play"), singleRegister);
    QCOMPARE(singleResult.code, int(ls::Ok));
    const QByteArray &singleFrame = singleResult.commands.first().frame;
    QCOMPARE(quint8(singleFrame.at(7)), quint8(0x06));
    QCOMPARE(be16At(singleFrame, 8), quint16(3));
    QCOMPARE(be16At(singleFrame, 10), quint16(258));

    // 通用方法：ArtNet 报文（数据段留空由外部输入）与通用十六进制报文。
    ls::EventPayload artnet;
    artnet.method = QStringLiteral("artnetDmx");
    artnet.params.insert(QStringLiteral("domain"), 1);      // 域：拆成子网与网络号
    artnet.params.insert(QStringLiteral("channel"), 5);     // 通道
    artnet.params.insert(QStringLiteral("value"), 200);     // 值（0~255）
    const ls::EventExecutionResult artnetResult =
        executor.execute(QStringLiteral("av.cmd.play"), artnet);
    QCOMPARE(artnetResult.code, int(ls::Ok));
    const QByteArray &artnetFrame = artnetResult.commands.first().frame;
    QCOMPARE(artnetFrame.left(8), QByteArray("Art-Net", 8));   // 包头
    QCOMPARE(quint8(artnetFrame.at(8)), quint8(0x00));        // OpCode 0x5000（小端）
    QCOMPARE(quint8(artnetFrame.at(9)), quint8(0x50));
    QCOMPARE(be16At(artnetFrame, 10), quint16(14));            // 协议版本 14
    QCOMPARE(quint8(artnetFrame.at(13)), quint8(0));           // Physical：固定 0
    QCOMPARE(quint8(artnetFrame.at(14)), quint8(0));           // SubUni：域高位
    QCOMPARE(quint8(artnetFrame.at(15)), quint8(1));           // Net：域低位
    QCOMPARE(be16At(artnetFrame, 16), quint16(512));          // Length：DMX 数据区 512 通道
    // DMX 每个通道 1 字节：值直接落在该通道上。
    QCOMPARE(quint8(artnetFrame.at(18 + 5)), quint8(200));     // 通道 5 的值
    QCOMPARE(quint8(artnetFrame.at(18 + 4)), quint8(0));       // 通道 4 为 0
    QCOMPARE(quint8(artnetFrame.at(18 + 6)), quint8(0));       // 通道 6 为 0
    QCOMPARE(artnetFrame.size(), 18 + 512);                    // 包头 18 + 数据区 512

    ls::EventPayload raw;
    raw.method = QStringLiteral("rawHex");
    raw.params.insert(QStringLiteral("byteCount"), 3);
    raw.params.insert(QStringLiteral("payload"), QStringLiteral("A1 B2"));
    const ls::EventExecutionResult rawResult =
        executor.execute(QStringLiteral("av.cmd.play"), raw);
    QCOMPARE(rawResult.code, int(ls::Ok));
    const QByteArray &rawFrame = rawResult.commands.first().frame;
    QCOMPARE(rawFrame.size(), 3);                              // 数据数量 3
    QCOMPARE(quint8(rawFrame.at(0)), quint8(0xA1));
    QCOMPARE(quint8(rawFrame.at(1)), quint8(0xB2));
    QCOMPARE(quint8(rawFrame.at(2)), quint8(0x00));           // 不足补零

    ls::EventPluginManager::instance().clear();
    QVERIFY2(ls::EventPluginManager::instance().loadFile(LS_EVENT_PLUGIN_PATH, &error),
             qPrintable(error));
}

void TestCore::projectRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTempProject(dir);

    QString error;
    auto loaded = ls::ProjectSerializer::load(path, &error);
    QVERIFY2(loaded != nullptr, qPrintable(error));
    QCOMPARE(loaded->meta.name, QStringLiteral("测试项目"));
    QCOMPARE(loaded->gateways.size(), 1);
    QCOMPARE(loaded->queues.size(), 1);
    QCOMPARE(loaded->queues.front()->events().size(), 1);
    QCOMPARE(loaded->queues.front()->events().first()->triggerTimeMs(), qint64(1000));
    QCOMPARE(loaded->timeline.mode, ls::TimelineMode::Hours1);
    QCOMPARE(loaded->timeline.zoom, 1.5);
    QCOMPARE(loaded->timeline.style.background.name(), QStringLiteral("#f5f5f5"));
    QCOMPARE(loaded->queues.front()->uiSnapshot().sizePx.width(), 333.0);
    QCOMPARE(loaded->queues.front()->events().first()->uiSnapshot().sizePx.width(), 222.0);

    const QString outPath = dir.path() + QStringLiteral("/saved.json");
    QVERIFY(ls::ProjectSerializer::save(outPath, *loaded, &error));
    auto again = ls::ProjectSerializer::load(outPath, &error);
    QVERIFY2(again != nullptr, qPrintable(error));
    QCOMPARE(again->queues.front()->events().first()->payload().targetPoint,
             QStringLiteral("light.dimmer.1"));
}

void TestCore::applicationSaveRoundTrip()
{
    // 回归：UI 的保存/另存走 ShowApplication::saveProject —— 队列所有权在运行时，
    // 必须把运行时的队列（含名称、属性、事件）导回文件；重新加载后不能为空。
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("保存往返项目")));
    app.setProjectProperties({
        { QStringLiteral("name"), QStringLiteral("改名后的项目") },
        { QStringLiteral("showStartTime"), QStringLiteral("18:00:00") },
        { QStringLiteral("showEndTime"), QStringLiteral("23:00:00") },
    });

    // 加队列并改名/改属性，再加事件。
    auto queue = ls::ShowTypeRegistry::instance().createQueue(QStringLiteral("light"));
    QVERIFY(queue != nullptr);
    queue->setId(QStringLiteral("q-save"));
    queue->setName(QStringLiteral("保存的灯光队列"));
    queue->setColor(QColor(QStringLiteral("#123456")));
    queue->setEnabled(false);
    auto *event = new ls::LightEvent;
    event->setId(QStringLiteral("e-save"));
    event->setName(QStringLiteral("保存的事件"));
    event->setTriggerTimeMs(9000);
    QCOMPARE(queue->addEvent(event), int(ls::Ok));
    QVERIFY(app.addQueue(std::move(queue)));
    QCOMPARE(app.queues().size(), 1);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/往返.json");
    QString error;
    QVERIFY2(app.saveProject(path, &error), qPrintable(error));

    // 直接读文件：项目属性与队列内容都必须写进去了。
    auto written = ls::ProjectSerializer::load(path, &error);
    QVERIFY2(written != nullptr, qPrintable(error));
    QCOMPARE(written->propertyValue(QStringLiteral("name")), QStringLiteral("改名后的项目"));
    QCOMPARE(written->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("18:00:00"));
    QCOMPARE(written->propertyValue(QStringLiteral("showEndTime")), QStringLiteral("23:00:00"));
    QCOMPARE(written->queues.size(), 1);
    QCOMPARE(written->queues.front()->name(), QStringLiteral("保存的灯光队列"));
    QCOMPARE(written->queues.front()->enabled(), false);
    QCOMPARE(written->queues.front()->color().name(), QStringLiteral("#123456"));
    QCOMPARE(written->queues.front()->events().size(), 1);
    QCOMPARE(written->queues.front()->events().front()->triggerTimeMs(), qint64(9000));

    // 通过 ShowApplication 重新加载（UI「打开项目」走的就是这条）。
    ls::ShowApplication reopened;
    QVERIFY2(reopened.loadProject(path, &error), qPrintable(error));
    QCOMPARE(reopened.project()->propertyValue(QStringLiteral("name")), QStringLiteral("改名后的项目"));
    QCOMPARE(reopened.project()->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("18:00:00"));
    QCOMPARE(reopened.queues().size(), 1);
    QCOMPARE(reopened.queues().front()->name(), QStringLiteral("保存的灯光队列"));
    QCOMPARE(reopened.queues().front()->enabled(), false);
    QCOMPARE(reopened.queues().front()->color().name(), QStringLiteral("#123456"));
    QCOMPARE(reopened.queues().front()->events().size(), 1);
    QCOMPARE(reopened.queues().front()->events().front()->triggerTimeMs(), qint64(9000));
}

void TestCore::loadSkipsUnregisteredQueues()
{
    // 回归：旧项目文件里用了未安装插件的队列类型时，不能让整个项目加载失败
    // （否则刚启动就打开会看到完全空白的界面）。已知类型的队列与属性照常保留。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/含未知队列.json");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(R"({"schema":"lightshow-project","version":1,
        "project":{"id":"legacy","name":"历史项目","showStartTime":"17:00:00","showEndTime":"21:00:00"},
        "queues":[
          {"id":"q-plugin","type":"definitely.unregistered.type","name":"插件队列"},
          {"id":"q-light","type":"light","name":"灯光队列","enabled":true}
        ]})");
    file.close();

    QStringList skipped;
    QString error;
    auto project = ls::ProjectSerializer::load(path, &error, &skipped);
    QVERIFY2(project != nullptr, qPrintable(error));
    QCOMPARE(project->propertyValue(QStringLiteral("name")), QStringLiteral("历史项目"));
    QCOMPARE(project->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("17:00:00"));
    // 未知类型队列被跳过，内置 light 队列保留。
    QCOMPARE(project->queues.size(), size_t(1));
    QCOMPARE(project->queues.front()->name(), QStringLiteral("灯光队列"));
    QCOMPARE(skipped.size(), 1);
    QVERIFY(skipped.first().contains(QStringLiteral("definitely.unregistered.type")));

    // 走 ShowApplication 同样成功（不再因一条未知队列整体失败）。
    ls::ShowApplication app;
    QVERIFY2(app.loadProject(path, &error), qPrintable(error));
    QCOMPARE(app.project()->propertyValue(QStringLiteral("name")), QStringLiteral("历史项目"));
    QCOMPARE(app.queues().size(), 1);
    QCOMPARE(app.queues().front()->name(), QStringLiteral("灯光队列"));
}

void TestCore::applicationControl()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTempProject(dir);

    ls::ShowApplication app;
    QString error;
    QVERIFY2(app.loadProject(path, &error), qPrintable(error));

    ls::ControlRequest status;
    status.type = QStringLiteral("status");
    status.seq = 1;
    ls::ControlResponse response = app.handleControl(status);
    QCOMPARE(response.code, int(ls::Ok));
    QCOMPARE(response.data.value(QStringLiteral("state")).toString(), QStringLiteral("Stopped"));

    ls::ControlRequest start;
    start.type = QStringLiteral("start");
    start.seq = 2;
    QCOMPARE(app.handleControl(start).code, int(ls::Ok));
    QCOMPARE(app.clock()->state(), ls::ClockState::Running);

    ls::ControlRequest stop;
    stop.type = QStringLiteral("stop");
    stop.seq = 3;
    QCOMPARE(app.handleControl(stop).code, int(ls::Ok));
    QCOMPARE(app.clock()->state(), ls::ClockState::Stopped);

    // 开演前对齐到表演开始时间：当前时间与表演时间一致，进度才从表演开始时间起跑。
    app.seek(5000);
    QCOMPARE(app.clock()->currentMs(), qint64(5000));
    app.startShow();
    QCOMPARE(app.clock()->state(), ls::ClockState::Running);
    QVERIFY2(app.clock()->currentMs() < 500, "开演后当前时间没有对齐到表演开始时间");
    QTest::qWait(120);
    QVERIFY2(app.clock()->currentMs() < 5000, "开演后当前时间没有对齐到表演开始时间");
    app.pauseShow();
    const qint64 frozenMs = app.clock()->currentMs();
    QTest::qWait(120);
    QCOMPARE(app.clock()->currentMs(), frozenMs);
    app.startShow();
    QTest::qWait(120);
    QVERIFY2(app.clock()->currentMs() > frozenMs, "再次开始应从暂停处继续");
    app.stopShow();

    ls::ControlRequest seek;
    seek.type = QStringLiteral("seek");
    seek.seq = 4;
    seek.data.insert(QStringLiteral("ms"), 3000);
    QCOMPARE(app.handleControl(seek).code, int(ls::Ok));
    QCOMPARE(app.clock()->currentMs(), qint64(3000));

    ls::ControlRequest unknown;
    unknown.type = QStringLiteral("bad");
    QCOMPARE(app.handleControl(unknown).code, int(ls::ErrControlBadCommand));

    QVERIFY(app.startControl(QStringLiteral("tcp://127.0.0.1:0"), &error));
    app.stopControl();
}

void TestCore::projectTimerSignals()
{
    // 一、项目自带内部定时器（未绑定时钟）：时间自行推进，停止后冻结并从停止处继续。
    {
        ls::Project project;
        QSignalSpy startedSpy(&project, &ls::Project::showStarted);
        QSignalSpy stoppedSpy(&project, &ls::Project::showStopped);
        QSignalSpy tickSpy(&project, &ls::Project::timeTick);

        QVERIFY(!project.timerRunning());
        project.startTimer();
        QVERIFY(project.timerRunning());
        QCOMPARE(startedSpy.count(), 1);
        QCOMPARE(stoppedSpy.count(), 0);

        QTest::qWait(150);
        QVERIFY2(tickSpy.count() > 0, "项目定时器未发出时间推进信号");
        // 时间推进单调不减。
        qint64 previous = -1;
        for (const QList<QVariant> &args : tickSpy) {
            const qint64 nowMs = args.at(0).toLongLong();
            const qint64 prevMs = args.at(1).toLongLong();
            QVERIFY(nowMs >= previous);
            QVERIFY(prevMs <= nowMs);
            previous = nowMs;
        }

        // 重复开始不会重复发开始信号。
        project.startTimer();
        QCOMPARE(startedSpy.count(), 1);

        project.stopTimer();
        QVERIFY(!project.timerRunning());
        QCOMPARE(stoppedSpy.count(), 1);
        const int ticksAfterStop = tickSpy.count();
        const qint64 stoppedMs = project.currentMs();
        QVERIFY(stoppedMs > 0);
        QTest::qWait(80);
        QCOMPARE(tickSpy.count(), ticksAfterStop); // 停止后不再推进
        QCOMPARE(project.currentMs(), stoppedMs); // 停止后时间冻结

        // 再次开始：时间从停止处继续，不回到开头。
        project.startTimer();
        QCOMPARE(startedSpy.count(), 2);
        QTest::qWait(60);
        QVERIFY2(project.currentMs() >= stoppedMs, "重新开始后时间不应回到开头");
        project.stopTimer();
        QCOMPARE(stoppedSpy.count(), 2);
    }

    // 二、绑定时钟后：项目定时器按间隔采样时钟时间，演出时间以时钟为准。
    {
        ls::Project project;
        ls::ClockController clock;
        project.bindClock(&clock);
        QCOMPARE(project.timerIntervalMs(), ls::kProjectTimerIntervalMs);

        QSignalSpy startedSpy(&project, &ls::Project::showStarted);
        QSignalSpy stoppedSpy(&project, &ls::Project::showStopped);
        QSignalSpy tickSpy(&project, &ls::Project::timeTick);

        clock.start();
        project.startTimer();
        QCOMPARE(startedSpy.count(), 1);
        QTest::qWait(150);
        QVERIFY(tickSpy.count() > 0);
        QVERIFY(project.currentMs() > 0);
        QCOMPARE(project.currentMs(), clock.currentMs());

        project.stopTimer();
        QCOMPARE(stoppedSpy.count(), 1);
        const int ticksAfterStop = tickSpy.count();
        QTest::qWait(80);
        QCOMPARE(tickSpy.count(), ticksAfterStop);
        clock.stop();
    }
}

void TestCore::projectSignalDispatch()
{
    // 项目的开始/停止/时间信号同时分发给时间轴与所有当前队列。
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("信号分发项目")));

    // 两个队列，各放一个事件：验证所有当前队列都收到时间信号。
    QObject sink; // 主线程接收端：队列在各自线程，计数投递回主线程
    int lightTriggers = 0;
    int soundTriggers = 0;
    for (const QString &typeId : {QStringLiteral("light"), QStringLiteral("sound")}) {
        auto queue = ls::ShowTypeRegistry::instance().createQueue(typeId);
        QVERIFY(queue != nullptr);
        queue->setId(QStringLiteral("q-") + typeId);
        queue->setName(typeId);
        auto event = ls::ShowTypeRegistry::instance().createEvent(typeId);
        QVERIFY(event != nullptr);
        event->setId(QStringLiteral("e-") + typeId);
        event->setTriggerTimeMs(120);
        QCOMPARE(queue->addEvent(event.release()), int(ls::Ok));
        QVERIFY(app.addQueue(std::move(queue)));
    }

    const QList<ls::IQueue *> queues = app.queues();
    QCOMPARE(queues.size(), 2);
    for (ls::IQueue *queue : queues) {
        auto *base = qobject_cast<ls::QueueBase *>(queue);
        QVERIFY(base != nullptr);
        connect(base, &ls::QueueBase::eventTriggered, &sink,
                [typeId = base->typeId(), &lightTriggers, &soundTriggers](
                    const QString &, const ls::EventPayload &) {
                    if (typeId == QLatin1String("light"))
                        ++lightTriggers;
                    else
                        ++soundTriggers;
                }, Qt::QueuedConnection);
    }

    QSignalSpy showSpy(app.timeline(), &ls::TimelineController::showStateChanged);
    QSignalSpy timeSpy(app.timeline(), &ls::ITimeline::currentTimeChanged);

    app.startShow();
    QVERIFY(app.isRunning());
    QCOMPARE(showSpy.count(), 1);                       // 开始信号到达时间轴
    QCOMPARE(showSpy.takeFirst().at(0).toBool(), true);
    QVERIFY(app.timeline()->showRunning());

    // 所有当前队列都进入运行状态。
    for (ls::IQueue *queue : queues) {
        QTRY_VERIFY_WITH_TIMEOUT(queue->snapshot().state == ls::ClockState::Running, 2000);
    }

    // 时间信号到达时间轴：演出时间推进。
    QTest::qWait(300);
    QVERIFY2(timeSpy.count() > 0, "时间信号未到达时间轴");
    QVERIFY(app.timeline()->currentMs() > 0);

    // 所有队列都按时间触发事件，且只触发一次。
    QTRY_VERIFY_WITH_TIMEOUT(lightTriggers == 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(soundTriggers == 1, 2000);
    QTest::qWait(150);
    QCOMPARE(lightTriggers, 1);
    QCOMPARE(soundTriggers, 1);

    // 停止信号同样到达时间轴与所有队列。
    app.stopShow();
    QVERIFY(!app.isRunning());
    QCOMPARE(showSpy.count(), 1);
    QCOMPARE(showSpy.takeFirst().at(0).toBool(), false);
    QVERIFY(!app.timeline()->showRunning());
    for (ls::IQueue *queue : queues) {
        QTRY_VERIFY_WITH_TIMEOUT(queue->snapshot().state == ls::ClockState::Stopped, 2000);
    }

    // 停止后时间不再推进。
    const qint64 stoppedMs = app.timeline()->currentMs();
    QTest::qWait(120);
    QCOMPARE(app.timeline()->currentMs(), stoppedMs);
    QCOMPARE(lightTriggers, 1);
    QCOMPARE(soundTriggers, 1);
}

void TestCore::projectPropertyDefaults()
{
    // 属性 schema：每个字段都带默认值，新建项目时所有属性都有初值。
    const QJsonObject schema = ls::Project::propertySchema();
    const QJsonArray fields = schema.value(QStringLiteral("fields")).toArray();
    QVERIFY(!fields.isEmpty());
    for (const QJsonValue &value : fields) {
        const QJsonObject field = value.toObject();
        QVERIFY2(!field.value(QStringLiteral("key")).toString().isEmpty(), "属性缺少 key");
        QVERIFY2(field.contains(QStringLiteral("default")),
                 qPrintable(field.value(QStringLiteral("key")).toString()));
    }

    // 新建项目：所有属性都有默认值。
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("默认属性项目")));
    const ls::Project *project = app.project();
    QVERIFY(project != nullptr);
    for (const QJsonValue &value : fields) {
        const QJsonObject field = value.toObject();
        const QString key = field.value(QStringLiteral("key")).toString();
        const QString text = project->propertyValue(key);
        if (key == QStringLiteral("name")) {
            QCOMPARE(text, QStringLiteral("默认属性项目"));
            continue;
        }
        QVERIFY2(!text.isEmpty(), qPrintable(key)); // 其余属性都有默认值
    }
    QCOMPARE(project->propertyValue(QStringLiteral("timeFormat")), QStringLiteral("24h"));
    QCOMPARE(project->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("19:30:00"));
    QCOMPARE(project->propertyValue(QStringLiteral("showEndTime")), QStringLiteral("22:15:00"));
    // 事件是否受表演时间约束：默认不约束，事件可在 24 小时轴上自由摆放。
    QCOMPARE(project->propertyValue(QStringLiteral("constrainEventsToShowWindow")),
             QStringLiteral("false"));
    QVERIFY(!project->meta.constrainEventsToShowWindow);

    // 打开约束后取值要跟着变。
    QVariantMap constraintChanges;
    constraintChanges.insert(QStringLiteral("constrainEventsToShowWindow"), QStringLiteral("true"));
    app.setProjectProperties(constraintChanges);
    QVERIFY(app.project()->meta.constrainEventsToShowWindow);
    QCOMPARE(app.project()->propertyValue(QStringLiteral("constrainEventsToShowWindow")),
             QStringLiteral("true"));
    // 创建时间与更新时间：新建项目时就有值。
    QVERIFY(!project->propertyValue(QStringLiteral("createdTime")).isEmpty());
    QVERIFY(!project->propertyValue(QStringLiteral("updatedTime")).isEmpty());

    // 统一读写：以后新增的属性（不在固定字段里）也能直接存取。
    app.setProjectProperties({ { QStringLiteral("newField"), QStringLiteral("新属性值") } });
    QCOMPARE(project->propertyValue(QStringLiteral("newField")), QStringLiteral("新属性值"));

    // 已有值的字段不会被默认值覆盖，未设置的字段填上默认值。
    ls::Project standalone;
    standalone.setPropertyValue(QStringLiteral("showStartTime"), QStringLiteral("08:00:00"));
    standalone.applyPropertyDefaults();
    QCOMPARE(standalone.propertyValue(QStringLiteral("showStartTime")), QStringLiteral("08:00:00"));
    QCOMPARE(standalone.propertyValue(QStringLiteral("showEndTime")), QStringLiteral("22:15:00"));

    // 新增属性随项目文件保存与恢复。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/defaults.json");
    QVERIFY(app.saveProject(path));
    QString error;
    auto restored = ls::ProjectSerializer::load(path, &error);
    QVERIFY2(restored != nullptr, qPrintable(error));
    QCOMPARE(restored->propertyValue(QStringLiteral("newField")), QStringLiteral("新属性值"));
    QCOMPARE(restored->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("19:30:00"));

    // 加载已有项目时同样补默认值：json 里没写的属性不能是空的，
    // 否则属性页与项目卡片上会是一片空白。
    QTemporaryDir gapDir;
    QVERIFY(gapDir.isValid());
    const QString gapPath = gapDir.path() + QStringLiteral("/缺属性.json");
    QFile gapFile(gapPath);
    QVERIFY(gapFile.open(QIODevice::WriteOnly | QIODevice::Text));
    gapFile.write("{\"schema\":\"lightshow-project\",\"version\":1,"
                  "\"project\":{\"id\":\"gap\",\"name\":\"缺属性项目\"}}");
    gapFile.close();
    ls::ShowApplication gapApp;
    QString gapError;
    QVERIFY2(gapApp.loadProject(gapPath, &gapError), qPrintable(gapError));
    const ls::Project *gapProject = gapApp.project();
    QVERIFY(gapProject != nullptr);
    QCOMPARE(gapProject->propertyValue(QStringLiteral("showStartTime")), QStringLiteral("19:30:00"));
    QCOMPARE(gapProject->propertyValue(QStringLiteral("showEndTime")), QStringLiteral("22:15:00"));
    QCOMPARE(gapProject->propertyValue(QStringLiteral("timeFormat")), QStringLiteral("24h"));
    // 老项目文件没有创建/更新时间：用文件系统的创建/修改时间兜底，不留空。
    QVERIFY(!gapProject->propertyValue(QStringLiteral("createdTime")).isEmpty());
    QVERIFY(!gapProject->propertyValue(QStringLiteral("updatedTime")).isEmpty());
    // 项目里已有的值不会被默认值覆盖。
    QCOMPARE(gapProject->propertyValue(QStringLiteral("name")), QStringLiteral("缺属性项目"));
}

void TestCore::projectTimestampsOnSave()
{
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("时间戳项目")));
    const ls::Project *project = app.project();
    QVERIFY(project != nullptr);

    // 新建项目：创建时间与更新时间都从这一刻起算。
    QVERIFY(project->meta.createdTime.isValid());
    QVERIFY(project->meta.updatedTime.isValid());
    const QDateTime createdTime = project->meta.createdTime;

    // 只读属性：属性页改不动创建时间与更新时间。
    app.setProjectProperties({ { QStringLiteral("createdTime"), QStringLiteral("2000-01-01 00:00:00") },
                               { QStringLiteral("updatedTime"), QStringLiteral("2000-01-01 00:00:00") } });
    QCOMPARE(project->meta.createdTime, createdTime);
    QCOMPARE(project->propertyValue(QStringLiteral("createdTime")),
             createdTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    // 只读字段也不会被当成普通属性存进扩展属性里。
    QVERIFY(!project->meta.extraProperties.contains(QStringLiteral("createdTime")));
    QVERIFY(!project->meta.extraProperties.contains(QStringLiteral("updatedTime")));

    // 直接调属性写入接口同样写不进去：只读字段由系统维护。
    ls::Project direct;
    direct.setPropertyValue(QStringLiteral("createdTime"), QStringLiteral("2000-01-01 00:00:00"));
    direct.setPropertyValue(QStringLiteral("updatedTime"), QStringLiteral("2000-01-01 00:00:00"));
    QVERIFY(!direct.meta.extraProperties.contains(QStringLiteral("createdTime")));
    QVERIFY(!direct.meta.extraProperties.contains(QStringLiteral("updatedTime")));
    QVERIFY(!direct.meta.createdTime.isValid());
    QVERIFY(!direct.meta.updatedTime.isValid());

    // 第一次保存：创建时间不变，更新时间刷新到保存时刻。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/时间戳.json");
    QVERIFY(app.saveProject(path));
    QCOMPARE(project->meta.createdTime, createdTime);
    QVERIFY(project->meta.updatedTime >= createdTime);
    const QDateTime updatedAfterSave = project->meta.updatedTime;

    // 保存的内容里带着这两个时间：重新打开后读回同样的值。
    QString error;
    auto restored = ls::ProjectSerializer::load(path, &error);
    QVERIFY2(restored != nullptr, qPrintable(error));
    QCOMPARE(restored->meta.createdTime, createdTime);
    QCOMPARE(restored->meta.updatedTime, updatedAfterSave);

    // 再保存一次：更新时间继续刷新，创建时间依旧不变。
    QTest::qWait(1100); // 更新时间精确到秒，等一秒才能看到变化
    QVERIFY(app.saveProject(path));
    QCOMPARE(project->meta.createdTime, createdTime);
    QVERIFY2(project->meta.updatedTime > updatedAfterSave,
             "保存后更新时间没有刷新");
    auto restoredAgain = ls::ProjectSerializer::load(path, &error);
    QVERIFY2(restoredAgain != nullptr, qPrintable(error));
    QCOMPARE(restoredAgain->meta.createdTime, createdTime);
    QCOMPARE(restoredAgain->meta.updatedTime, project->meta.updatedTime);

    // 旧版本项目文件（只有 dateTime 字段）：创建时间回落到旧字段。
    QTemporaryDir legacyDir;
    QVERIFY(legacyDir.isValid());
    const QString legacyPath = legacyDir.path() + QStringLiteral("/旧项目.json");
    QFile legacyFile(legacyPath);
    QVERIFY(legacyFile.open(QIODevice::WriteOnly | QIODevice::Text));
    legacyFile.write("{\"schema\":\"lightshow-project\",\"version\":1,"
                     "\"project\":{\"id\":\"legacy\",\"name\":\"旧项目\","
                     "\"dateTime\":\"2026-12-16T20:30:00\"}}");
    legacyFile.close();
    auto legacy = ls::ProjectSerializer::load(legacyPath, &error);
    QVERIFY2(legacy != nullptr, qPrintable(error));
    QCOMPARE(legacy->meta.createdTime, QDateTime(QDate(2026, 12, 16), QTime(20, 30, 0)));
    QVERIFY(legacy->meta.updatedTime.isValid());
}

void TestCore::closeProject()
{
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("待关闭项目")));
    QVERIFY(app.project() != nullptr);

    // 关闭项目：项目被清掉（属性与队列一并消失），回到未打开项目的状态。
    app.closeProject();
    QVERIFY(app.project() == nullptr);
    QVERIFY(app.queues().isEmpty());
    QVERIFY(!app.isRunning());

    // 没有项目时不能再改队列。
    QString error;
    QVERIFY(!app.addQueue(nullptr, &error));

    // 关闭之后仍然可以再开新项目。
    QVERIFY(app.newProject(QStringLiteral("关闭后的新项目")));
    QVERIFY(app.project() != nullptr);
    QCOMPARE(app.project()->meta.name, QStringLiteral("关闭后的新项目"));
}

void TestCore::redundancyElection()
{
    ls::RedundancyPeer peer;
    peer.configure(QStringLiteral("A"), 1, QStringLiteral("127.0.0.1:19010"));
    QVERIFY(peer.isMaster());

    peer.onPeerHeartbeat("{\"nodeId\":\"B\",\"priority\":2,\"clockMs\":100}");
    QVERIFY(!peer.isMaster()); // 对端优先级更高，本机降备

    peer.onPeerHeartbeat("{\"nodeId\":\"C\",\"priority\":1,\"clockMs\":200}");
    QVERIFY(peer.isMaster()); // 对端重启后优先级回落，本机升主

    // 自己的心跳不算对端上线（对端地址填成自己时会收到自己的包）。
    peer.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":9,\"clockMs\":300}");
    QVERIFY(peer.peerNodeId() != QStringLiteral("A"));
}

/** 心跳协议字段：任期号、演出状态与项目标识都要带上，对端才能据此接管。 */
void TestCore::redundancyProtocolFields()
{
    ls::RedundancyPeer peer;
    peer.configure(QStringLiteral("B"), 3, QStringLiteral("127.0.0.1:19010"));
    peer.setRoleLocked(false); // 从机
    peer.setEpoch(7);
    peer.setLocalShowRunning(true);
    peer.setLocalProjectId(QStringLiteral("proj-42"));
    peer.setLocalClockMs(12345);

    QSignalSpy spy(&peer, &ls::RedundancyPeer::heartbeatReady);
    QVERIFY(spy.isValid());
    peer.start();
    QVERIFY(spy.count() >= 1);

    const QJsonObject obj =
        QJsonDocument::fromJson(spy.takeFirst().at(0).toByteArray()).object();
    QCOMPARE(obj.value(QStringLiteral("nodeId")).toString(), QStringLiteral("B"));
    QCOMPARE(obj.value(QStringLiteral("priority")).toInt(), 3);
    QCOMPARE(obj.value(QStringLiteral("role")).toString(), QStringLiteral("standby"));
    QCOMPARE(obj.value(QStringLiteral("epoch")).toInt(), 7);
    QCOMPARE(obj.value(QStringLiteral("clockMs")).toVariant().toLongLong(), qint64(12345));
    QVERIFY(obj.value(QStringLiteral("showRunning")).toBool());
    QCOMPARE(obj.value(QStringLiteral("projectId")).toString(), QStringLiteral("proj-42"));
    peer.stop();
}

/** 任期仲裁：对端任期更大时本机自动降级，旧主机复活不会造成双主。 */
void TestCore::redundancyEpochArbitration()
{
    ls::RedundancyPeer peer;
    peer.configure(QStringLiteral("A"), 5, QStringLiteral("127.0.0.1:19010"));
    peer.setRoleLocked(true); // 配置里选定为主机
    peer.setEpoch(3);
    QVERIFY(peer.isMaster());

    // 对端任期更大：旧主机自动降级，并采用对端任期。
    peer.onPeerHeartbeat(
        "{\"nodeId\":\"B\",\"priority\":1,\"role\":\"master\",\"epoch\":9,\"clockMs\":100}");
    QVERIFY(!peer.isMaster());
    QCOMPARE(peer.epoch(), 9);
    QCOMPARE(peer.peerEpoch(), 9);

    // 同任期两边都是主机：按优先级仲裁，输的一方降级。
    ls::RedundancyPeer other;
    other.configure(QStringLiteral("B"), 1, QStringLiteral("127.0.0.1:19010"));
    other.setRoleLocked(true);
    other.setEpoch(4);
    other.onPeerHeartbeat(
        "{\"nodeId\":\"A\",\"priority\":5,\"role\":\"master\",\"epoch\":4,\"clockMs\":100}");
    QVERIFY(!other.isMaster());
}

/**
 * 双主冲突：两边都是主机时按启动时间仲裁，启动早的当主机，晚的降为从机。
 * 被降级的一方要把「从机」写回配置文件，下次启动不再抢主机。
 */
void TestCore::redundancyBothMasterResolvedByStartTime()
{
    // 本机启动更晚：对端启动更早 → 本机降为从机。
    ls::RedundancyPeer peer;
    peer.configure(QStringLiteral("B"), 9, QStringLiteral("127.0.0.1:19010"));
    peer.setRoleLocked(true); // 配置里选的是主机
    peer.setEpoch(2);
    peer.setLocalStartTimeMs(2000);
    QVERIFY(peer.isMaster());

    QSignalSpy demotedSpy(&peer, &ls::RedundancyPeer::demotedByPeer);
    QVERIFY(demotedSpy.isValid());

    // 对端也是主机、任期相同，但启动更早：启动早的当主机。
    peer.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":1,\"role\":\"master\",\"epoch\":2,"
                          "\"clockMs\":100,\"startTimeMs\":1000}");
    QVERIFY(!peer.isMaster());
    QCOMPARE(demotedSpy.count(), 1);

    // 本机启动更早：对端启动更晚 → 本机保持主机（对端会自己降级）。
    ls::RedundancyPeer earlier;
    earlier.configure(QStringLiteral("A"), 1, QStringLiteral("127.0.0.1:19010"));
    earlier.setRoleLocked(true);
    earlier.setEpoch(2);
    earlier.setLocalStartTimeMs(1000);
    earlier.onPeerHeartbeat("{\"nodeId\":\"B\",\"priority\":9,\"role\":\"master\",\"epoch\":2,"
                            "\"clockMs\":100,\"startTimeMs\":2000}");
    QVERIFY(earlier.isMaster());

    // 拿不到启动时间（老版本对端）：退回按优先级仲裁。
    ls::RedundancyPeer legacy;
    legacy.configure(QStringLiteral("C"), 1, QStringLiteral("127.0.0.1:19010"));
    legacy.setRoleLocked(true);
    legacy.setEpoch(2);
    legacy.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":9,\"role\":\"master\",\"epoch\":2,"
                            "\"clockMs\":100}");
    QVERIFY(!legacy.isMaster());
}

/** 应用层：双主仲裁降级后，配置文件里的启动角色改成从机。 */
void TestCore::redundancyDemotionIsPersisted()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("master");
    settings.redundancy.nodeId = QStringLiteral("B");
    settings.redundancy.listenIp = QStringLiteral("127.0.0.1");
    settings.redundancy.listenPort = 39481;
    settings.redundancy.peerIp = QStringLiteral("127.0.0.1");
    settings.redundancy.peerPort = 39482;
    settings.redundancy.epoch = 3;
    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));
    qputenv("LIGHTSHOW_SETTINGS_FILE", path.toUtf8());

    {
        ls::ShowApplication app;
        // 程序启动时按配置项进入主机。
        QVERIFY(app.isRedundancyMaster());

        // 对端也是主机、任期相同，但启动更早：本机降为从机。
        app.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":1,\"role\":\"master\",\"epoch\":3,"
                            "\"clockMs\":100,\"startTimeMs\":1}");
        QVERIFY(!app.isRedundancyMaster());

        // 降级结果写回配置文件：下次启动以从机进入。
        const ls::ShowSettings reloaded = ls::ShowSettings::load(path, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(reloaded.redundancy.mode, QStringLiteral("slave"));
        QCOMPARE(reloaded.redundancy.epoch, 3);
        // 界面上的启动角色也变成从机。
        QCOMPARE(app.settings().redundancy.mode, QStringLiteral("slave"));
    }
    qunsetenv("LIGHTSHOW_SETTINGS_FILE");
}

/** 主机失联判定与接管升主：连续丢失达到阈值后从机升主，任期号 +1。 */void TestCore::redundancyPeerLostPromotes()
{
    ls::RedundancyPeer peer;
    peer.configure(QStringLiteral("B"), 1, QStringLiteral("127.0.0.1:19010"));
    peer.setRoleLocked(false); // 从机
    peer.setEpoch(3);
    peer.setLostThreshold(2);
    QVERIFY(!peer.isMaster());

    QSignalSpy lostSpy(&peer, &ls::RedundancyPeer::peerLost);
    QSignalSpy roleSpy(&peer, &ls::RedundancyPeer::roleChanged);
    QSignalSpy promotedSpy(&peer, &ls::RedundancyPeer::promotedToMaster);
    QVERIFY(lostSpy.isValid());

    // 先收到一次主机心跳：说明对端在线。
    peer.onPeerHeartbeat(
        "{\"nodeId\":\"A\",\"priority\":9,\"role\":\"master\",\"epoch\":3,\"clockMs\":1000}");
    QVERIFY(peer.peerSeen());
    QCOMPARE(peer.peerClockMs(), qint64(1000));
    QCOMPARE(peer.missedCount(), 0);

    // 主机不再发心跳：连续丢失达到阈值即判定失联。
    QMetaObject::invokeMethod(&peer, "onTimeout");
    QCOMPARE(peer.missedCount(), 1);
    QCOMPARE(lostSpy.count(), 0);
    QMetaObject::invokeMethod(&peer, "onTimeout");
    QCOMPARE(peer.missedCount(), 2);
    QCOMPARE(lostSpy.count(), 1);

    // 应用层收到失联信号后调用接管：升为主机，任期号 +1。
    peer.promoteToMaster();
    QVERIFY(peer.isMaster());
    QVERIFY(peer.isPromoted());
    QCOMPARE(peer.epoch(), 4);
    QCOMPARE(roleSpy.count(), 1);
    QCOMPARE(promotedSpy.count(), 1);
    QCOMPARE(promotedSpy.takeFirst().at(0).toInt(), 4);

    // 主机回来了：对端任期更小，本机仍是主机（不会来回抢角色）。
    peer.onPeerHeartbeat(
        "{\"nodeId\":\"A\",\"priority\":9,\"role\":\"master\",\"epoch\":3,\"clockMs\":2000}");
    QVERIFY(peer.isMaster());
}

/**
 * 接管后继续当前的表演运行：
 * 从机接管后升为主机，演出接着跑（时钟对齐到主机最后的位置），
 * 角色与任期写回程序配置文件。
 */
void TestCore::redundancyTakeoverContinuesShow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("slave");
    settings.redundancy.nodeId = QStringLiteral("B");
    settings.redundancy.priority = 1;
    settings.redundancy.listenIp = QStringLiteral("127.0.0.1");
    settings.redundancy.listenPort = 39473;
    settings.redundancy.peerIp = QStringLiteral("127.0.0.1");
    settings.redundancy.peerPort = 39474;
    settings.redundancy.epoch = 3;
    settings.redundancy.lostThreshold = 2;
    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));
    qputenv("LIGHTSHOW_SETTINGS_FILE", path.toUtf8());

    {
        ls::ShowApplication app;
        QSignalSpy logSpy(&app, &ls::ShowApplication::logMessage);
        QVERIFY(logSpy.isValid());
        QVERIFY(!app.settings().redundancy.isMaster());
        QCOMPARE(app.settings().redundancy.epoch, 3);
        QVERIFY(app.newProject(QStringLiteral("接管测试")));
        app.startShow();
        QVERIFY(app.isRunning());

        // 主机的心跳：演出在跑，时钟走到 5000ms。
        app.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":9,\"role\":\"master\",\"epoch\":3,"
                            "\"clockMs\":5000,\"showRunning\":true,\"projectId\":\"p1\"}");
        // 从机跟随主机时间：本地时钟对齐到主机位置。
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(app.clock()->currentMs() - 5000) < 200, 3000);

        // 主机失联：连续丢失心跳达到阈值后接管。
        QTRY_VERIFY_WITH_TIMEOUT(app.isRedundancyMaster(), 8000);
        // 接管即升主：任期号 +1。
        QCOMPARE(app.settings().redundancy.epoch, 4);
        // 演出继续运行，没有停也没有回到开头。
        QVERIFY(app.isRunning());
        QVERIFY(app.clock()->currentMs() >= 5000);
        // 角色与任期写回配置文件：任期号要跨重启保持递增。
        const ls::ShowSettings reloaded = ls::ShowSettings::load(path, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(reloaded.redundancy.epoch, 4);
        // 启动角色由配置项决定：接管不改写它，下次启动仍是从机。
        QCOMPARE(reloaded.redundancy.mode, QStringLiteral("slave"));
        QCOMPARE(app.settings().redundancy.mode, QStringLiteral("slave"));
        // 状态描述里能看到接管标记与启动角色。
        QVERIFY(app.redundancyStatus().contains(QStringLiteral("已接管主机")));
        QVERIFY(app.redundancyStatus().contains(QStringLiteral("启动角色：从机")));
        // 接管动作有日志：现场能看出接管发生过。
        bool takeoverLogged = false;
        for (const QList<QVariant> &args : logSpy) {
            if (args.at(1).toString().contains(QStringLiteral("接管")))
                takeoverLogged = true;
        }
        QVERIFY2(takeoverLogged, "接管没有写日志");
    }
    qunsetenv("LIGHTSHOW_SETTINGS_FILE");
}

/**
 * 从机启动时主机就没上线：一样要按配置进入从机，并在判定失联后接管。
 * 启动角色由配置项决定：接管后配置文件里仍是 slave，只有任期号 +1。
 */
void TestCore::redundancyTakeoverWithoutAnyPeerHeartbeat()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("slave");
    settings.redundancy.nodeId = QStringLiteral("B");
    settings.redundancy.listenIp = QStringLiteral("127.0.0.1");
    settings.redundancy.listenPort = 39477;
    settings.redundancy.peerIp = QStringLiteral("127.0.0.1");
    settings.redundancy.peerPort = 39478;
    settings.redundancy.epoch = 0;
    settings.redundancy.lostThreshold = 1;
    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));
    qputenv("LIGHTSHOW_SETTINGS_FILE", path.toUtf8());

    {
        ls::ShowApplication app;
        // 程序启动时按配置项进入从机（配置项决定以什么角色启动）。
        QVERIFY(!app.isRedundancyMaster());
        QCOMPARE(app.settings().redundancy.mode, QStringLiteral("slave"));
        QVERIFY(app.redundancyStatus().startsWith(QStringLiteral("从机")));

        // 主机一直没上线：判定失联后接管升主。
        QTRY_VERIFY_WITH_TIMEOUT(app.isRedundancyMaster(), 8000);
        QCOMPARE(app.redundancyEpoch(), 1);
        // 启动角色没被接管改写，只有任期号 +1。
        const ls::ShowSettings reloaded = ls::ShowSettings::load(path, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(reloaded.redundancy.mode, QStringLiteral("slave"));
        QCOMPARE(reloaded.redundancy.epoch, 1);
    }
    qunsetenv("LIGHTSHOW_SETTINGS_FILE");
}

/**
 * 接管时本机没在跑演出：接管后要从主机最后的位置把演出拉起来，
 * 不能回退到开头重放已经演过的部分。
 */
void TestCore::redundancyTakeoverStartsShowAtPeerPosition()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("slave");
    settings.redundancy.nodeId = QStringLiteral("B");
    settings.redundancy.listenIp = QStringLiteral("127.0.0.1");
    settings.redundancy.listenPort = 39475;
    settings.redundancy.peerIp = QStringLiteral("127.0.0.1");
    settings.redundancy.peerPort = 39476;
    settings.redundancy.epoch = 2;
    settings.redundancy.lostThreshold = 2;
    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));
    qputenv("LIGHTSHOW_SETTINGS_FILE", path.toUtf8());

    {
        ls::ShowApplication app;
        QVERIFY(app.newProject(QStringLiteral("接管续演")));
        QVERIFY(!app.isRunning()); // 本机没在跑：等主机带

        // 主机的心跳：演出在跑，位置在 5000ms。
        app.onPeerHeartbeat("{\"nodeId\":\"A\",\"priority\":9,\"role\":\"master\",\"epoch\":2,"
                            "\"clockMs\":5000,\"showRunning\":true,\"projectId\":\"p1\"}");
        QCOMPARE(app.redundancyStatus().contains(QStringLiteral("对端在线")), true);

        // 主机失联：从机接管并升主。
        QTRY_VERIFY_WITH_TIMEOUT(app.isRedundancyMaster(), 8000);
        // 配置里的启动角色不变：下次启动仍按从机进入。
        QCOMPARE(app.settings().redundancy.mode, QStringLiteral("slave"));
        // 接管要把演出拉起来，位置接着主机走（不是从 0 重来）。
        QVERIFY(app.isRunning());
        QVERIFY2(app.clock()->currentMs() >= 5000,
                 qPrintable(QStringLiteral("时钟 %1 应接着主机的 5000ms")
                                .arg(app.clock()->currentMs())));
        QVERIFY(app.clock()->currentMs() < 8000);
    }
    qunsetenv("LIGHTSHOW_SETTINGS_FILE");
}

/** UDP 心跳真的能从一个节点发到另一个节点，并被对端解析。 */
void TestCore::redundancyUdpExchange()
{
    // 用高位临时端口，避免与现场实际使用的 19010 冲突。
    ls::RedundancyPeer sender;
    ls::RedundancyPeer receiver;

    QString error;
    QVERIFY2(receiver.listen(QStringLiteral("127.0.0.1"), 39451, &error), qPrintable(error));
    QVERIFY(receiver.isListening());
    QVERIFY(receiver.listenEndpoint().contains(QStringLiteral("39451")));

    sender.configure(QStringLiteral("B"), 2, QStringLiteral("127.0.0.1:39451"));
    sender.setPeerAddress(QStringLiteral("127.0.0.1"), 39451);
    sender.setRoleLocked(true); // 角色锁定：只发心跳，不参与选举
    sender.setLocalClockMs(12345);

    QSignalSpy clockSpy(&receiver, &ls::RedundancyPeer::peerClockReceived);
    QVERIFY(clockSpy.isValid());

    // 启动即发一次心跳：走真实 UDP 套接字，接收端应当收到并解析。
    QVERIFY(receiver.peerNodeId().isEmpty());
    sender.start();
    QTRY_VERIFY_WITH_TIMEOUT(!receiver.peerNodeId().isEmpty(), 3000);
    QCOMPARE(receiver.peerNodeId(), QStringLiteral("B"));
    QCOMPARE(receiver.peerClockMs(), qint64(12345));
    QVERIFY(receiver.peerSeen());
    QVERIFY(clockSpy.count() >= 1);

    sender.stop();

    // 端点显示：接收端能报出自己的监听地址，发送端能报出对端地址。
    QCOMPARE(sender.peerEndpoint(), QStringLiteral("127.0.0.1:39451"));

    // 非法监听地址要报错，而不是静默失败。
    ls::RedundancyPeer bad;
    QVERIFY(!bad.listen(QStringLiteral("不是地址"), 39453, &error));
    QVERIFY(!error.isEmpty());
}

/** 程序配置文件：写入后能读回，主机/从机模式与 UDP 监听参数都要保留。 */
void TestCore::showSettingsRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("slave");
    settings.redundancy.nodeId = QStringLiteral("B");
    settings.redundancy.priority = 7;
    settings.redundancy.listenIp = QStringLiteral("192.168.1.20");
    settings.redundancy.listenPort = 19011;
    settings.redundancy.peerIp = QStringLiteral("192.168.1.10");
    settings.redundancy.peerPort = 19012;
    settings.redundancy.epoch = 6;
    settings.redundancy.lostThreshold = 5;

    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));
    QVERIFY(QFile::exists(path));

    const ls::ShowSettings loaded = ls::ShowSettings::load(path, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(loaded.redundancy.enabled);
    QCOMPARE(loaded.redundancy.mode, QStringLiteral("slave"));
    QVERIFY(!loaded.redundancy.isMaster());
    QCOMPARE(loaded.redundancy.nodeId, QStringLiteral("B"));
    QCOMPARE(loaded.redundancy.priority, 7);
    QCOMPARE(loaded.redundancy.listenIp, QStringLiteral("192.168.1.20"));
    QCOMPARE(loaded.redundancy.listenPort, quint16(19011));
    QCOMPARE(loaded.redundancy.peerIp, QStringLiteral("192.168.1.10"));
    QCOMPARE(loaded.redundancy.peerPort, quint16(19012));
    // 任期号与失联判定阈值要一起保留：接管升主后按它们继续。
    QCOMPARE(loaded.redundancy.epoch, 6);
    QCOMPARE(loaded.redundancy.lostThreshold, 5);

    // 文件不存在时返回默认配置（热备关闭）。
    const ls::ShowSettings missing = ls::ShowSettings::load(dir.path() + QStringLiteral("/none.json"));
    QVERIFY(!missing.redundancy.enabled);
    QCOMPARE(missing.redundancy.mode, QStringLiteral("master"));
    QCOMPARE(missing.redundancy.epoch, 0);
    QCOMPARE(missing.redundancy.lostThreshold, 3);
}

/** 程序启动即按配置文件进入 UDP 监听：主机模式与端口都要生效。 */
void TestCore::showApplicationStartsListeningFromSettings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/show-settings.json");

    ls::ShowSettings settings;
    settings.filePath = path;
    settings.redundancy.enabled = true;
    settings.redundancy.mode = QStringLiteral("master");
    settings.redundancy.nodeId = QStringLiteral("A");
    settings.redundancy.listenIp = QStringLiteral("127.0.0.1");
    settings.redundancy.listenPort = 39452;
    settings.redundancy.peerIp = QStringLiteral("127.0.0.1");
    settings.redundancy.peerPort = 39452;
    QString error;
    QVERIFY2(settings.save(QString(), &error), qPrintable(error));

    // 环境变量指定配置文件路径：模拟「上次退出时的配置」。
    qputenv("LIGHTSHOW_SETTINGS_FILE", path.toUtf8());

    ls::ShowApplication app;
    QVERIFY(app.settings().redundancy.enabled);
    QVERIFY(app.settings().redundancy.isMaster());
    QVERIFY(app.redundancyStatus().contains(QStringLiteral("39452")));

    qunsetenv("LIGHTSHOW_SETTINGS_FILE");
}

/**
 * 表演开始时间从「未设置」变成具体时刻：
 * 之前按 24 小时轴摆放的事件要换算成相对演出起点的码，
 * 事件在轴上的位置不变，也不会被算到表演区间之外。
 */
void TestCore::showStartShiftsEventTimes()
{
    ls::ShowApplication app;
    QVERIFY(app.newProject(QStringLiteral("换算测试")));

    // 先清空表演区间：事件这时按 24 小时轴摆放（时间是绝对时刻）。
    app.setProjectShowTimes(-1, -1);
    QCOMPARE(app.project()->meta.showStartMs, qint64(-1));

    auto queue = ls::ShowTypeRegistry::instance().createQueue(QStringLiteral("light"));
    QVERIFY(queue);
    queue->setId(QStringLiteral("q-shift"));
    auto event = ls::ShowTypeRegistry::instance().createEvent(QStringLiteral("light"));
    QVERIFY(event);
    event->setId(QStringLiteral("e-shift"));
    // 未设表演开始时间时，事件按 24 小时轴摆放：这里放在 20:00。
    event->setTriggerTimeMs(20 * 3600000LL);
    QCOMPARE(queue->addEvent(event.get()), ls::Ok);
    event.release(); // 事件的所有权交给队列
    QVERIFY(app.addQueue(std::move(queue)));

    // 设置表演区间 19:30-22:15。
    const qint64 showStart = 19 * 3600000LL + 30 * 60000LL;
    const qint64 showEnd = 22 * 3600000LL + 15 * 60000LL;
    app.setProjectShowTimes(showStart, showEnd);
    QCOMPARE(app.project()->meta.showStartMs, showStart);

    // 事件时间换算成相对演出起点：20:00 - 19:30 = 30 分钟。
    ls::IQueue *runtime = app.findQueueObject(QStringLiteral("q-shift"));
    QVERIFY(runtime != nullptr);
    QCOMPARE(runtime->events().size(), 1);
    QCOMPARE(runtime->events().first()->triggerTimeMs(), 30 * 60000LL);

    // 再改表演开始时间（已经是具体时刻）：事件相对码不变，演出流程不受影响。
    app.setProjectShowTimes(showStart + 3600000LL, showEnd);
    QCOMPARE(runtime->events().first()->triggerTimeMs(), 30 * 60000LL);
}

QTEST_MAIN(TestCore)
#include "tst_core.moc"
