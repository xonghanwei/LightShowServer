#include "UiViewModel.h"

#include "lightshow/EventMethod.h"
#include "lightshow/Registry.h"
#include "lightshow/Settings.h"
#include "lightshow/Timeline.h"

#include <QCoreApplication>
#include <QDate>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QTime>
#include <QUuid>

#include <algorithm>

namespace {

/**
 * 事件属性字段的中文名：事件类型的 schema 里只存字段名，
 * 属性页按这张表显示；表里没有的字段直接显示原名。
 */
QString eventFieldLabel(const QString &key)
{
    static const QHash<QString, QString> labels = {
        { QStringLiteral("name"), QStringLiteral("名称") },
        { QStringLiteral("color"), QStringLiteral("颜色") },
        { QStringLiteral("timeMs"), QStringLiteral("触发时间") },
        { QStringLiteral("targetPoint"), QStringLiteral("目标点位") },
        { QStringLiteral("action"), QStringLiteral("动作") },
        { QStringLiteral("value"), QStringLiteral("数值") },
        { QStringLiteral("method"), QStringLiteral("方法") },
        { QStringLiteral("methodSlot"), QStringLiteral("方法槽") },
        { QStringLiteral("delayMs"), QStringLiteral("延时(毫秒)") },
        { QStringLiteral("id"), QStringLiteral("事件 ID") },
        { QStringLiteral("typeId"), QStringLiteral("事件类型") },
    };
    return labels.value(key, key);
}

/** 内部方法名 → 协议显示名：属性页只读显示当前统一协议。 */
QString protocolOfMethod(const QString &method)
{
    if (method == QStringLiteral("artnetDmx"))
        return QStringLiteral("ArtNet");
    if (method == QStringLiteral("rawHex"))
        return QStringLiteral("通用十六进制");
    return QStringLiteral("Modbus TCP");
}

/** 协议字段按十六进制显示：固定字节数、补零、大写（Modbus 报文里就是十六进制）。 */
QString hexTextOf(const QVariant &value, int bytes)
{
    bool ok = false;
    const int number = value.toInt(&ok);
    if (!ok)
        return value.toString();
    return QStringLiteral("%1").arg(number, bytes * 2, 16, QLatin1Char('0')).toUpper();
}

/** 解析用户填的十六进制（允许 0x 前缀与空格）。 */
bool parseHexText(const QString &text, int *value)
{
    QString cleaned = text.trimmed();
    if (cleaned.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive))
        cleaned = cleaned.mid(2);
    cleaned.remove(QLatin1Char(' '));
    if (cleaned.isEmpty())
        return false;
    bool ok = false;
    const int number = cleaned.toInt(&ok, 16);
    if (!ok)
        return false;
    if (value)
        *value = number;
    return true;
}

QVariantMap eventPayloadFields(const ls::EventPayload &payload)
{
    QVariantMap result;
    result.insert(QStringLiteral("method"), payload.method);
    result.insert(QStringLiteral("methodSlot"), payload.methodSlot);
    result.insert(QStringLiteral("targetPoint"), payload.targetPoint);
    result.insert(QStringLiteral("action"), ls::pointActionToString(payload.action));
    result.insert(QStringLiteral("value"), payload.value);
    result.insert(QStringLiteral("delayMs"), payload.delayMs);
    return result;
}

/** 网关连接参数：按 uplinkType 分组取，兼容扁平结构。 */
QVariantMap gatewayUplinkParams(const ls::GatewaySpec &gateway)
{
    QVariantMap params = gateway.uplinkParams.value(gateway.uplinkType).toMap();
    if (params.isEmpty() && gateway.uplinkParams.contains(QStringLiteral("host")))
        params = gateway.uplinkParams;
    return params;
}

/** 网关配置项（供配置窗口编辑）。 */
QVariantMap gatewayConfigMap(const ls::GatewaySpec &gateway)
{
    const QVariantMap params = gatewayUplinkParams(gateway);
    QVariantMap map;
    map.insert(QStringLiteral("id"), gateway.id);
    map.insert(QStringLiteral("name"), gateway.name);
    map.insert(QStringLiteral("number"), gateway.number);
    map.insert(QStringLiteral("enabled"), gateway.enabled);
    map.insert(QStringLiteral("protocol"), gateway.protocol);
    map.insert(QStringLiteral("uplinkType"), gateway.uplinkType.isEmpty()
                                                   ? gateway.protocol : gateway.uplinkType);
    map.insert(QStringLiteral("host"), params.value(QStringLiteral("host")).toString());
    map.insert(QStringLiteral("port"), params.value(QStringLiteral("port")).toInt());
    map.insert(QStringLiteral("username"), params.value(QStringLiteral("username")).toString());
    map.insert(QStringLiteral("password"), params.value(QStringLiteral("password")).toString());
    map.insert(QStringLiteral("topic"), params.value(QStringLiteral("topic")).toString());
    return map;
}

/** 刻度是否一致：只有真正变化时才重建界面上的刻度元素。 */
bool sameTicks(const QVector<ls::TimelineTick> &left, const QVector<ls::TimelineTick> &right)
{
    if (left.size() != right.size())
        return false;
    for (int i = 0; i < left.size(); ++i) {
        const ls::TimelineTick &a = left.at(i);
        const ls::TimelineTick &b = right.at(i);
        if (a.level != b.level || a.timeMs != b.timeMs || a.weight != b.weight
            || a.lengthPx != b.lengthPx || a.widthPx != b.widthPx || a.label != b.label
            || !qFuzzyCompare(a.positionPx, b.positionPx)) {
            return false;
        }
    }
    return true;
}

} // namespace

UiViewModel::UiViewModel(QObject *parent)
    : QObject(parent)
{
    m_refreshTimer.setInterval(200);
    connect(&m_refreshTimer, &QTimer::timeout, this, &UiViewModel::onRefreshTimer);
    connect(&m_app, &ls::ShowApplication::statusChanged, this, &UiViewModel::onCoreStatus);
    connect(&m_app, &ls::ShowApplication::logMessage, this, &UiViewModel::onCoreLog);
    connect(m_app.clock(), &ls::ClockController::tick, this, &UiViewModel::onClockTick);
    connect(m_app.timeline(), &ls::ITimeline::configChanged,
            this, &UiViewModel::onTimelineConfigChanged);
    connect(m_app.timeline(), &ls::ITimeline::windowChanged,
            this, &UiViewModel::onTimelineConfigChanged);
    connect(m_app.timeline(), &ls::ITimeline::currentTimeChanged,
            this, &UiViewModel::onTimelineConfigChanged);
    m_refreshTimer.start();
    loadDefaultDirectory();
    // 自动保存：改动后延时合并写盘；程序关闭时再存一次。
    m_autoSaveTimer.setSingleShot(true);
    m_autoSaveTimer.setInterval(2000);
    connect(&m_autoSaveTimer, &QTimer::timeout, this, &UiViewModel::autoSaveProject);
    refreshAll();
    // 启动日志：程序起来了先记一条，后面的加载过程按顺序追加。
    onCoreLog(1, QStringLiteral("程序已启动"));
    // 统一协议：程序配置项决定所有事件用哪种协议。
    applyEventProtocol(readEventProtocolFromConfig());
    // 热备在核心构造时已按配置文件启动：这里补一条日志，方便现场确认状态。
    if (m_app.settings().redundancy.enabled)
        onCoreLog(1, QStringLiteral("热备已启动: ") + m_app.redundancyStatus());
}

UiViewModel::~UiViewModel()
{
    // 核心析构时还会发信号（停演、状态刷新、时间推进）：
    // 这里先把连接断开，否则回调会落到已经释放的成员上（写已释放的容器 → 崩溃）。
    m_refreshTimer.stop();
    disconnect(&m_app, nullptr, this, nullptr);
    disconnect(m_app.clock(), nullptr, this, nullptr);
    disconnect(m_app.timeline(), nullptr, this, nullptr);
}

QString UiViewModel::projectName() const
{
    return m_app.project() ? m_app.project()->meta.name : QStringLiteral("未加载项目");
}

QString UiViewModel::status() const
{
    if (!m_app.project())
        return QStringLiteral("未加载项目");
    return running() ? QStringLiteral("运行中") : QStringLiteral("已停止");
}

bool UiViewModel::running() const
{
    return m_app.isRunning();
}

void UiViewModel::onCoreStatus()
{
    refreshAll();
}

QString UiViewModel::logFilePath() const
{
    // 日志按天分文件，默认放在程序目录的 logs 下；
    // 程序目录不可写（装在系统盘）时退回用户数据目录。
    QString dir = QDir(QCoreApplication::applicationDirPath())
                      .absoluteFilePath(QStringLiteral("logs"));
    if (!QDir().mkpath(dir)) {
        dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                  .absoluteFilePath(QStringLiteral("logs"));
        QDir().mkpath(dir);
    }
    return QDir(dir).absoluteFilePath(QStringLiteral("lightshow-%1.log")
                                          .arg(QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))));
}

void UiViewModel::openLogFile()
{
    const QString path = logFilePath();
    if (!QFile::exists(path))
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void UiViewModel::writeLogToFile(const QString &line)
{
    // 日志必须落盘：出问题后现场能翻到记录。
    QFile file(logFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    QTextStream out(&file);
    out << line << Qt::endl;
    out.flush();
    file.close();
}

void UiViewModel::onCoreLog(int level, const QString &message)
{
    // 日志格式：时间 + 类型 + 内容。
    static const char *levelNames[] = { "调试", "信息", "警告", "错误", "致命" };
    const QString name = level >= 0 && level < 5
                          ? QString::fromUtf8(levelNames[level]) : QStringLiteral("信息");
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString line = QStringLiteral("%1  %2  %3").arg(stamp, name, message);
    m_logLines.append(line);
    writeLogToFile(line);
    m_logEntries.append(QVariantMap {
        { QStringLiteral("time"), stamp },
        { QStringLiteral("level"), name },
        { QStringLiteral("text"), message } });
    if (m_logLines.size() > 2000) {
        m_logLines.remove(0, m_logLines.size() - 2000);
        m_logEntries.remove(0, m_logEntries.size() - 2000);
    }
    emit logChanged();
}

void UiViewModel::onClockTick(qint64 nowMs, qint64 prevMs)
{
    Q_UNUSED(nowMs)
    Q_UNUSED(prevMs)
    if (m_lastTimelineRefresh.elapsed() >= 80)
        refreshTimeline();
}

void UiViewModel::onTimelineConfigChanged()
{
    refreshTimeline();
    refreshQueues();
}

void UiViewModel::onRefreshTimer()
{
    refreshTimeline();
    refreshQueues();
}

void UiViewModel::refreshAll()
{
    refreshPalette();
    refreshTimeline();
    refreshProjectInfo();
    refreshQueues();
    emit statusChanged();
}

void UiViewModel::refreshTimeline()
{
    m_lastTimelineRefresh.restart();
    const ls::TimelineSnapshot snapshot = m_app.timeline()->snapshot();
    QVariantMap map;
    map.insert(QStringLiteral("mode"), ls::timelineModeToString(snapshot.config.mode));
    map.insert(QStringLiteral("modeName"), ls::timelineModeDisplayName(snapshot.config.mode));
    map.insert(QStringLiteral("currentMs"), snapshot.currentMs);
    map.insert(QStringLiteral("durationMs"), snapshot.config.durationMs);
    map.insert(QStringLiteral("windowStartMs"), snapshot.config.windowStartMs);
    map.insert(QStringLiteral("progressRatio"), snapshot.progressRatio);
    map.insert(QStringLiteral("pixelsPerMinute"), snapshot.pixelsPerMinute);
    map.insert(QStringLiteral("contentWidthPx"), snapshot.contentWidthPx);
    map.insert(QStringLiteral("zoom"), snapshot.config.zoom);
    map.insert(QStringLiteral("background"), snapshot.config.style.background.name());
    // 表演起止时间：时间轴是整天 24 小时制，演出时刻要加上开始时间才是轴上时刻。
    map.insert(QStringLiteral("showStartMs"), showStartMs());
    map.insert(QStringLiteral("showEndMs"), showEndMs());
    map.insert(QStringLiteral("currentAbsoluteMs"), snapshot.currentMs + showStartMs());
    m_timeline = map;

    // 刻度只在真正变化时重建：播放头每 80ms 刷新一次，若每次都重建刻度数组，
    // 界面上的刻度元素会被反复销毁重建，缩放与播放都会明显卡顿。
    if (!sameTicks(snapshot.ticks, m_tickCache)) {
        m_tickCache = snapshot.ticks;
        QVariantList ticks;
        QVariantList labels;
        ticks.reserve(snapshot.ticks.size());
        // 所有标签共用一个高度基准（统一放在最高的刻度线之上），
        // 否则标签会落在不同刻度级别上，高低错落、看起来参差不齐。
        const ls::TimelineStyle &style = snapshot.config.style;
        const int labelAnchorPx = qMax(qMax(style.hour.lengthPx + 4,
                                            style.minute.lengthPx + 6),
                                      style.second.lengthPx + 4);
        for (const ls::TimelineTick &tick : snapshot.ticks) {
            const ls::TimelineTickLevelStyle *tickStyle = &style.minute;
            if (tick.level == ls::TimelineTickLevel::Hour)
                tickStyle = &style.hour;
            else if (tick.level == ls::TimelineTickLevel::Second)
                tickStyle = &style.second;

            QVariantMap tickMap;
            tickMap.insert(QStringLiteral("positionPx"), tick.positionPx);
            tickMap.insert(QStringLiteral("label"), tick.label);
            tickMap.insert(QStringLiteral("level"), ls::timelineTickLevelToString(tick.level));
            tickMap.insert(QStringLiteral("color"), tickStyle->color.name());
            tickMap.insert(QStringLiteral("widthPx"), tick.widthPx);
            tickMap.insert(QStringLiteral("lengthPx"), tick.lengthPx);
            tickMap.insert(QStringLiteral("weight"), tick.weight);
            tickMap.insert(QStringLiteral("fontSize"), tickStyle->labelFontSize);
            ticks.append(tickMap);
            // 带标签的刻度单独成表：界面只为标签创建文本元素，避免每个刻度都多一个文本。
            if (!tick.label.isEmpty()) {
                QVariantMap labelMap;
                labelMap.insert(QStringLiteral("positionPx"), tick.positionPx);
                labelMap.insert(QStringLiteral("label"), tick.label);
                labelMap.insert(QStringLiteral("color"), tickStyle->color.name());
                labelMap.insert(QStringLiteral("fontSize"), tickStyle->labelFontSize);
                labelMap.insert(QStringLiteral("lengthPx"), labelAnchorPx);
                labels.append(labelMap);
            }
        }
        m_ticks = ticks;
        m_tickLabels = labels;
        emit ticksChanged();
    }
    emit timelineChanged();
}

bool UiViewModel::hasProject() const
{
    return m_app.project() != nullptr;
}

qint64 UiViewModel::showStartMs() const
{
    // 表演开始时间：时间轴上的绝对起点（未设置时按 0 处理，即与演出起点重合）。
    const ls::Project *project = m_app.project();
    if (!project || project->meta.showStartMs < 0)
        return 0;
    return project->meta.showStartMs;
}

qint64 UiViewModel::showEndMs() const
{
    // 表演结束时间：演出区间的终点（未设置时返回 -1，界面不限制进度条）。
    const ls::Project *project = m_app.project();
    if (!project || project->meta.showEndMs < 0)
        return -1;
    return project->meta.showEndMs;
}

void UiViewModel::refreshProjectInfo()
{
    QVariantMap info;
    const ls::Project *project = m_app.project();
    info.insert(QStringLiteral("name"), project ? project->meta.name : QString());
    info.insert(QStringLiteral("timeFormat"),
                project ? project->meta.timeFormat : QStringLiteral("24h"));
    // 创建时间与更新时间：系统维护，卡片与属性页只读显示。
    const QDateTime createdTime = project ? project->meta.createdTime : QDateTime();
    const QDateTime updatedTime = project ? project->meta.updatedTime : QDateTime();
    info.insert(QStringLiteral("createdTimeText"),
                createdTime.isValid() ? createdTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                      : QString());
    info.insert(QStringLiteral("updatedTimeText"),
                updatedTime.isValid() ? updatedTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                      : QString());
    info.insert(QStringLiteral("createdTimeValid"), createdTime.isValid());
    info.insert(QStringLiteral("updatedTimeValid"), updatedTime.isValid());
    info.insert(QStringLiteral("configFile"), project ? project->meta.configFile : QString());
    // 事件是否受表演时间约束：放进项目信息里，属性改动才能触发界面刷新。
    info.insert(QStringLiteral("constrainEventsToShowWindow"),
                project && project->meta.constrainEventsToShowWindow
                    ? QStringLiteral("true") : QStringLiteral("false"));

    QVariantList gateways;
    if (project) {
        for (const ls::GatewaySpec &gateway : project->gateways) {
            const QVariantMap uplink = gatewayUplinkParams(gateway);
            QVariantMap map;
            map.insert(QStringLiteral("id"), gateway.id);
            map.insert(QStringLiteral("name"), gateway.name);
            map.insert(QStringLiteral("protocol"), gateway.protocol);
            map.insert(QStringLiteral("enabled"), gateway.enabled);
            map.insert(QStringLiteral("host"), uplink.value(QStringLiteral("host")).toString());
            map.insert(QStringLiteral("port"), uplink.value(QStringLiteral("port")).toInt());
            map.insert(QStringLiteral("username"), uplink.value(QStringLiteral("username")).toString());
            map.insert(QStringLiteral("topic"), uplink.value(QStringLiteral("topic")).toString());
            map.insert(QStringLiteral("downlinkCount"), gateway.downlinkPorts.size());
            gateways.append(map);
        }
    }
    info.insert(QStringLiteral("gateways"), gateways);

    const ls::UiVisualSpec ui = project ? project->uiSnapshot() : ls::UiVisualSpec();
    QVariantMap uiMap;
    uiMap.insert(QStringLiteral("color"), ui.color.name());
    uiMap.insert(QStringLiteral("background"), ui.background.name());
    uiMap.insert(QStringLiteral("borderColor"), ui.borderColor.name());
    uiMap.insert(QStringLiteral("textColor"), ui.textColor.name());
    uiMap.insert(QStringLiteral("widthPx"), ui.sizePx.width());
    uiMap.insert(QStringLiteral("heightPx"), ui.sizePx.height());
    uiMap.insert(QStringLiteral("radiusPx"), ui.radiusPx);
    uiMap.insert(QStringLiteral("fontSize"), ui.fontSize);
    uiMap.insert(QStringLiteral("visible"), ui.visible);
    info.insert(QStringLiteral("ui"), uiMap);

    m_projectInfo = info;
    emit projectInfoChanged();
}

void UiViewModel::refreshPalette()
{
    QVariantList palette;
    const QStringList ids = ls::ShowTypeRegistry::instance().typeIds();
    for (const QString &typeId : ids) {
        const ls::ShowTypeDescriptor descriptor = ls::ShowTypeRegistry::instance().descriptor(typeId);
        if (!descriptor.valid())
            continue;
        QVariantMap item;
        item.insert(QStringLiteral("typeId"), typeId);
        // 卡片 id：插件按标准全局唯一 ID（UUID）配置的规范 id，
        // 外部按这个 id 引用卡片不会与实例 id 混淆。
        item.insert(QStringLiteral("cardId"), cardIdOf(typeId));
        // 排序键：插件卡片用协议地址（01 起顺序），其余按类型 id。
        item.insert(QStringLiteral("sortKey"),
                    descriptor.defaultPayload.params.value(QStringLiteral("address")).toString());
        item.insert(QStringLiteral("name"), descriptor.name);
        item.insert(QStringLiteral("color"), descriptor.color.name());
        item.insert(QStringLiteral("pluginId"), descriptor.pluginId);
        item.insert(QStringLiteral("category"), descriptor.category);
        item.insert(QStringLiteral("widthPx"), descriptor.eventUi.sizePx.width());
        item.insert(QStringLiteral("heightPx"), descriptor.eventUi.sizePx.height());
        item.insert(QStringLiteral("allowedEventTypes"),
                    QJsonArray::fromStringList(descriptor.allowedEventTypes.values()).toVariantList());
        palette.append(item);
    }
    // 卡片按分类与协议地址排序：界面顺序稳定（不随哈希顺序漂移），
    // 插件卡片按起始地址先后排列（如 01、02…）。
    const auto sortKeyOf = [](const QVariantMap &item) {
        const QString address = item.value(QStringLiteral("sortKey")).toString();
        return address.isEmpty()
                   ? item.value(QStringLiteral("typeId")).toString().rightJustified(8, QChar('0'))
                   : address.rightJustified(8, QChar('0'));
    };
    std::sort(palette.begin(), palette.end(), [&sortKeyOf](const QVariant &left, const QVariant &right) {
        const QVariantMap leftMap = left.toMap();
        const QVariantMap rightMap = right.toMap();
        const QString leftCategory = leftMap.value(QStringLiteral("category")).toString();
        const QString rightCategory = rightMap.value(QStringLiteral("category")).toString();
        if (leftCategory != rightCategory)
            return leftCategory < rightCategory;
        return sortKeyOf(leftMap) < sortKeyOf(rightMap);
    });
    m_palette = palette;
    emit paletteChanged();
}

QVariantMap UiViewModel::eventToMap(ls::IEvent *event, double pixelsPerMinute) const
{
    QVariantMap map;
    if (!event)
        return map;
    const ls::UiVisualSpec ui = event->uiSnapshot();
    map.insert(QStringLiteral("id"), event->id());
    map.insert(QStringLiteral("name"), event->name());
    map.insert(QStringLiteral("typeId"), event->typeId());
    map.insert(QStringLiteral("color"), event->color().name());
    map.insert(QStringLiteral("timeMs"), event->triggerTimeMs());
    map.insert(QStringLiteral("enabled"), event->enabled());
    map.insert(QStringLiteral("triggerable"), event->triggerable());
    // 事件时间相对表演起点（领域模型保持相对码，触发逻辑依赖它）。
    // 轨道定位用绝对时刻：队列事件轨道与时间轴同一套坐标，两者才能一一对应。
    const qint64 absoluteMs = event->triggerTimeMs() + showStartMs();
    map.insert(QStringLiteral("absoluteTimeMs"), absoluteMs);
    map.insert(QStringLiteral("xPx"), absoluteMs / 60000.0 * pixelsPerMinute);
    map.insert(QStringLiteral("widthPx"), ui.sizePx.width());
    map.insert(QStringLiteral("heightPx"), ui.sizePx.height());
    map.insert(QStringLiteral("background"), ui.background.name());
    map.insert(QStringLiteral("borderColor"), ui.borderColor.name());
    map.insert(QStringLiteral("textColor"), ui.textColor.name());
    map.insert(QStringLiteral("fontSize"), ui.fontSize);
    map.insert(QStringLiteral("shape"), ls::uiShapeToString(ui.shape));
    map.insert(QStringLiteral("toolTip"), ui.toolTip);
    const QVariantMap payload = eventPayloadFields(event->payload());
    for (auto it = payload.cbegin(); it != payload.cend(); ++it)
        map.insert(it.key(), it.value());
    return map;
}

void UiViewModel::refreshQueues()
{
    const double pixelsPerMinute = m_timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
    QVariantList queues;
    for (ls::IQueue *queue : m_app.queues()) {
        if (!queue)
            continue;
        const ls::UiVisualSpec ui = queue->uiSnapshot();
        const ls::QueueSnapshot snapshot = queue->snapshot();
        QVariantMap queueMap;
        queueMap.insert(QStringLiteral("id"), queue->id());
        queueMap.insert(QStringLiteral("name"), queue->name());
        queueMap.insert(QStringLiteral("typeId"), queue->typeId());
        queueMap.insert(QStringLiteral("color"), queue->color().name());
        queueMap.insert(QStringLiteral("enabled"), queue->enabled());
        // 关联网关（项目里的网关 id）：该队列的事件触发内容发给这个网关。
        queueMap.insert(QStringLiteral("gatewayId"), queue->gatewayId());
        queueMap.insert(QStringLiteral("widthPx"), ui.sizePx.width());
        queueMap.insert(QStringLiteral("heightPx"), ui.sizePx.height());
        queueMap.insert(QStringLiteral("background"), ui.background.name());

        QVariantList events;
        for (ls::IEvent *event : queue->events()) {
            QVariantMap eventMap = eventToMap(event, pixelsPerMinute);
            bool triggered = false;
            for (const ls::EventSnapshot &eventSnapshot : snapshot.events) {
                if (eventSnapshot.id == event->id()) {
                    triggered = eventSnapshot.triggered;
                    break;
                }
            }
            eventMap.insert(QStringLiteral("triggered"), triggered);
            events.append(eventMap);
        }
        queueMap.insert(QStringLiteral("events"), events);
        queues.append(queueMap);
    }
    // 内容没有变化时不重建界面：播放过程中定时刷新若每次都重建队列卡片，
    // 会让卡片上的事件元素反复销毁重建，造成卡顿。
    if (queues == m_queues)
        return;
    m_queues = queues;
    emit queuesChanged();
}

void UiViewModel::setError(const QString &message)
{
    m_lastError = message;
    emit errorChanged();
    if (!message.isEmpty())
        onCoreLog(3, message);
}

bool UiViewModel::openProject(const QString &path)
{
    QString error;
    if (!m_app.loadProject(path, &error)) {
        setError(error);
        return false;
    }
    m_lastError.clear();
    emit errorChanged();
    m_currentProjectPath = path;
    refreshPalette();
    refreshAll();
    // 打开后立即保存一次：把加载后规范化过的内容写回文件。
    saveProject(path);
    m_projectDirty = false;
    return true;
}

void UiViewModel::closeProject()
{
    // 关闭项目：属性与队列都由后端清掉，这里只负责收尾的界面刷新。
    m_app.closeProject();
    // 当前项目文件路径一起清掉：之后再保存会走另存为。
    m_currentProjectPath.clear();
    refreshAll();
}

bool UiViewModel::openProjectUrl(const QUrl &url)
{
    // 对话框只给路径，URL 转换与读取都在后端完成。
    return openProject(localFilePath(url));
}

bool UiViewModel::saveProjectUrl(const QUrl &url)
{
    // 对话框只给路径，URL 转换与写盘都在后端完成。
    return saveProject(localFilePath(url));
}

bool UiViewModel::saveProjectInDirectory(const QString &directory, const QString &fileName)
{
    // 目录与文件名由界面给出，路径拼接、后缀补全与写盘都在后端完成。
    QString name = fileName.trimmed();
    if (name.isEmpty()) {
        setError(QStringLiteral("文件名不能为空"));
        return false;
    }
    // 项目文件是自定义加密格式：后缀统一 .lsproj（填了别的后缀也换掉）。
    if (name.endsWith(QStringLiteral(".lsproj"), Qt::CaseInsensitive))
        name = name.left(name.size() - QStringLiteral(".lsproj").size());
    name += QStringLiteral(".lsproj");
    const QDir dir(directory);
    if (!dir.exists()) {
        setError(QStringLiteral("目录不存在: ") + dir.absolutePath());
        return false;
    }
    return saveProject(dir.absoluteFilePath(name));
}

bool UiViewModel::saveProject(const QString &path)
{
    QString error;
    if (!m_app.saveProject(path, &error)) {
        setError(error);
        return false;
    }
    m_currentProjectPath = path;
    // 保存刷新了项目的「更新时间」：卡片上的属性行立刻显示新的时间。
    refreshProjectInfo();
    onCoreLog(1, QStringLiteral("项目已保存: ") + path);
    return true;
}

void UiViewModel::markProjectDirty()
{
    if (!m_app.project())
        return;
    m_projectDirty = true;
    m_autoSaveTimer.start();
}

QString UiViewModel::defaultProjectPath(const QString &name) const
{
    const QString dir = defaultProjectDirectory();
    const QString base = name.trimmed().isEmpty() ? QStringLiteral("未命名项目") : name.trimmed();
    QString path = QDir(dir).absoluteFilePath(base + QStringLiteral(".lsproj"));
    int index = 1;
    while (QFile::exists(path)) {
        path = QDir(dir).absoluteFilePath(QStringLiteral("%1-%2.lsproj").arg(base).arg(index));
        ++index;
    }
    return path;
}

bool UiViewModel::autoSaveProject()
{
    if (!m_app.project())
        return false;
    QString path = m_currentProjectPath;
    if (path.isEmpty()) {
        const ls::Project *project = m_app.project();
        path = defaultProjectPath(project ? project->meta.name : QString());
    } else if (!path.endsWith(QStringLiteral(".lsproj"), Qt::CaseInsensitive)) {
        // 打开的是旧版明文项目：自动保存时改成加密格式的后缀，别再写明文文件。
        path = QFileInfo(path).absolutePath() + QLatin1Char('/')
               + QFileInfo(path).completeBaseName() + QStringLiteral(".lsproj");
    }
    // 写盘前先备份上一版：自动保存会覆盖原文件，留个 .bak 便于回退。
    if (QFile::exists(path)) {
        QFile::remove(path + QStringLiteral(".bak"));
        QFile::copy(path, path + QStringLiteral(".bak"));
    }
    if (!saveProject(path))
        return false;
    m_projectDirty = false;
    onCoreLog(0, QStringLiteral("已自动保存: ") + path);
    return true;
}

QVariantList UiViewModel::queueTypeOptions() const
{
    // 只有能建队列的类型才算队列类型：事件类型（插件的音视频卡片等）不在其中。
    // 顺序固定：内置类型按枚举顺序在前，插件提供的类型按名称在后。
    const ls::ShowTypeRegistry &registry = ls::ShowTypeRegistry::instance();
    QStringList pluginTypes;
    QVariantList options;
    for (int i = 0; i <= static_cast<int>(ls::ShowTypeId::Custom); ++i) {
        const ls::ShowTypeId id = static_cast<ls::ShowTypeId>(i);
        const QString typeId = ls::showTypeIdToString(id);
        const ls::ShowTypeDescriptor descriptor = registry.descriptor(typeId);
        if (!descriptor.queueFactory)
            continue;
        options.append(QVariantMap {
            { QStringLiteral("typeId"), typeId },
            { QStringLiteral("name"), descriptor.name.isEmpty() ? typeId : descriptor.name } });
    }
    for (const QString &typeId : registry.typeIds()) {
        const ls::ShowTypeDescriptor descriptor = registry.descriptor(typeId);
        if (!descriptor.queueFactory)
            continue;
        if (options.size() > 0) {
            bool builtin = false;
            for (const QVariant &entry : options) {
                if (entry.toMap().value(QStringLiteral("typeId")).toString() == typeId)
                    builtin = true;
            }
            if (builtin)
                continue;
        }
        pluginTypes.append(typeId);
    }
    pluginTypes.sort();
    for (const QString &typeId : pluginTypes) {
        const ls::ShowTypeDescriptor descriptor = registry.descriptor(typeId);
        options.append(QVariantMap {
            { QStringLiteral("typeId"), typeId },
            { QStringLiteral("name"), descriptor.name.isEmpty() ? typeId : descriptor.name } });
    }
    return options;
}

QVariantMap UiViewModel::listDirectory(const QString &path) const
{
    QVariantMap result;
    const QString target = path.trimmed().isEmpty() ? defaultProjectDirectory() : path;
    const QDir dir(target);

    result.insert(QStringLiteral("path"), dir.absolutePath());
    result.insert(QStringLiteral("name"),
                  dir.dirName().isEmpty() ? dir.absolutePath() : dir.dirName());
    result.insert(QStringLiteral("exists"), dir.exists());

    QVariantList dirs;
    QVariantList files;
    result.insert(QStringLiteral("dirs"), dirs);
    result.insert(QStringLiteral("files"), files);
    if (!dir.exists())
        return result;

    // 上级目录：盘符根目录没有上级，这里保持指向自身。
    const QString parent = QDir(dir.absoluteFilePath(QStringLiteral(".."))).absolutePath();
    result.insert(QStringLiteral("parent"), parent);
    result.insert(QStringLiteral("parentName"),
                  QDir(parent).dirName().isEmpty() ? parent : QDir(parent).dirName());

    const QStringList dirEntries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QString &name : dirEntries) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), name);
        entry.insert(QStringLiteral("path"), dir.absoluteFilePath(name));
        dirs.append(entry);
    }
    result.insert(QStringLiteral("dirs"), dirs);

    const QStringList fileEntries =
        dir.entryList(QStringList{QStringLiteral("*.lsproj"), QStringLiteral("*.json")},
                      QDir::Files | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QString &name : fileEntries) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), name);
        entry.insert(QStringLiteral("path"), dir.absoluteFilePath(name));
        files.append(entry);
    }
    result.insert(QStringLiteral("files"), files);
    return result;
}

QVariantList UiViewModel::availableDrives() const
{
    QVariantList drives;
    for (char letter = 'A'; letter <= 'Z'; ++letter) {
        const QString root = QString(QLatin1Char(letter)) + QStringLiteral(":/");
        const QFileInfo info(root);
        if (!info.exists() || !info.isDir())
            continue;
        QVariantMap drive;
        drive.insert(QStringLiteral("name"), QString(QLatin1Char(letter)) + QStringLiteral(":"));
        drive.insert(QStringLiteral("path"), root);
        drives.append(drive);
    }
    return drives;
}

QString UiViewModel::localFilePath(const QUrl &url) const
{
    if (url.isLocalFile())
        return url.toLocalFile();
    return url.toString();
}

QUrl UiViewModel::localFileUrl(const QString &path) const
{
    return QUrl::fromLocalFile(path);
}

QUrl UiViewModel::defaultProjectDirectoryUrl() const
{
    return QUrl::fromLocalFile(defaultProjectDirectory());
}

QUrl UiViewModel::defaultSaveFileUrl() const
{
    // 另存为的默认文件名取项目名；文件名里的非法字符换成下划线。
    QString name = projectName().trimmed();
    if (name.isEmpty())
        name = QStringLiteral("project");
    const QString illegal = QStringLiteral("\\/:*?\"<>|");
    for (const QChar &ch : illegal)
        name.replace(ch, QLatin1Char('_'));
    return QUrl::fromLocalFile(
        QDir(defaultProjectDirectory()).absoluteFilePath(name + QStringLiteral(".lsproj")));
}

QString UiViewModel::configFilePath() const
{
    // 允许用环境变量指定配置文件位置（测试与多实例部署用）。
    const QByteArray override = qgetenv("LIGHTSHOW_CONFIG");
    if (!override.isEmpty())
        return QString::fromLocal8Bit(override);
    return QDir(QCoreApplication::applicationDirPath())
        .absoluteFilePath(QStringLiteral("lightshow.ini"));
}

void UiViewModel::loadDefaultDirectory()
{
    QSettings settings(configFilePath(), QSettings::IniFormat);
    const QString dir = settings.value(QStringLiteral("Projects/DefaultDirectory"))
                            .toString().trimmed();
    // 配置指向的目录不存在时忽略这条配置，回退到默认推导。
    m_defaultDirectory = (!dir.isEmpty() && QFileInfo(dir).isDir()) ? dir : QString();
}

/** 读取程序配置里的统一协议。 */
QString UiViewModel::readEventProtocolFromConfig() const
{
    QSettings settings(configFilePath(), QSettings::IniFormat);
    const QString protocol = settings.value(QStringLiteral("Events/Protocol"))
                                 .toString().trimmed();
    return protocol.isEmpty() ? QStringLiteral("Modbus TCP") : protocol;
}

/** 把统一协议应用到方法表：所有事件都用这个协议对应的方法。 */
void UiViewModel::applyEventProtocol(const QString &protocol)
{
    m_eventProtocol = protocol;
    const QString method = ls::protocolMethodName(protocol);
    ls::EventMethodRegistry::instance().setEventProtocol(method);
    // 已有事件一并纠正：所有事件统一用这一个方法，不能各用各的。
    for (ls::IQueue *queue : m_app.queues()) {
        if (!queue)
            continue;
        for (ls::IEvent *event : queue->events()) {
            if (!event)
                continue;
            ls::EventPayload payload = event->payload();
            payload.method = method;
            payload.methodSlot = ls::EventMethodRegistry::instance()
                                     .slotOf(event->typeId(), method);
            event->setPayload(payload);
        }
    }
    emit eventProtocolChanged();
    onCoreLog(1, QStringLiteral("统一协议: ") + protocol);
}

bool UiViewModel::setEventProtocol(const QString &protocol)
{
    if (protocol.trimmed().isEmpty())
        return false;
    // 写程序配置文件（ini）：只改这一项，其余配置保留。
    QSettings settings(configFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("Events/Protocol"), protocol);
    settings.sync();
    applyEventProtocol(protocol);
    return true;
}

bool UiViewModel::setDefaultProjectDirectory(const QString &path)
{
    const QString dir = QDir(path).absolutePath();
    if (!QFileInfo(dir).isDir())
        return false;
    // 写 ini 配置：只改这一项，其余配置（如统一协议）保留。
    QSettings settings(configFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("Projects/DefaultDirectory"), dir);
    settings.sync();
    m_defaultDirectory = dir;
    return true;
}

bool UiViewModel::setDefaultProjectDirectoryUrl(const QUrl &url)
{
    // 对话框只给路径，URL 转换与写配置文件都在后端完成。
    return setDefaultProjectDirectory(localFilePath(url));
}

QString UiViewModel::defaultProjectDirectory() const
{
    // 配置文件里的默认目录优先，其次当前项目所在目录，最后用户主目录。
    if (!m_defaultDirectory.isEmpty())
        return m_defaultDirectory;
    if (!m_currentProjectPath.isEmpty())
        return QFileInfo(m_currentProjectPath).absolutePath();
    return QDir::homePath();
}

QString UiViewModel::currentProjectPath() const
{
    return m_currentProjectPath;
}

bool UiViewModel::newProject(const QString &name)
{
    QString error;
    if (!m_app.newProject(name, &error)) {
        setError(error);
        return false;
    }
    refreshAll();
    // 新建后立即保存到默认路径：之后的改动自动写回这个文件。
    const QString path = defaultProjectPath(name);
    saveProject(path);
    m_projectDirty = false;
    return true;
}

bool UiViewModel::start()
{
    m_app.startShow();
    refreshAll();
    return running();
}

void UiViewModel::stop()
{
    // 结束表演：真正停止，时钟保留当前时刻。
    // 再次开始表演时核心会先把时钟对齐到表演开始时间，
    // 进度因此从表演开始时间重新开始跑。
    m_app.stopShow();
    refreshAll();
}

void UiViewModel::seek(double ms)
{
    m_app.seek(static_cast<qint64>(ms));
    refreshTimeline();
}

QVariantList UiViewModel::projectFields() const
{
    // 属性页字段清单来自项目的属性 schema：新建/编辑项目的属性页按它生成。
    QVariantList fields;
    const QJsonObject schema = ls::Project::propertySchema();
    const QJsonArray schemaFields = schema.value(QStringLiteral("fields")).toArray();
    for (const QJsonValue &value : schemaFields) {
        const QJsonObject fieldObj = value.toObject();
        QVariantMap field;
        field.insert(QStringLiteral("key"), fieldObj.value(QStringLiteral("key")).toString());
        field.insert(QStringLiteral("label"), fieldObj.value(QStringLiteral("label")).toString());
        field.insert(QStringLiteral("type"), fieldObj.value(QStringLiteral("type")).toString());
        QVariantList options;
        const QJsonArray schemaOptions = fieldObj.value(QStringLiteral("options")).toArray();
        for (const QJsonValue &optionValue : schemaOptions) {
            const QJsonObject optionObj = optionValue.toObject();
            QVariantMap option;
            option.insert(QStringLiteral("value"), optionObj.value(QStringLiteral("value")).toString());
            option.insert(QStringLiteral("label"), optionObj.value(QStringLiteral("label")).toString());
            options.append(option);
        }
        field.insert(QStringLiteral("options"), options);
        fields.append(field);
    }
    return fields;
}

QVariant UiViewModel::projectProperty(const QString &field) const
{
    const ls::Project *project = m_app.project();
    if (!project)
        return QVariant();
    // 属性读写统一走项目自身的 schema 入口：以后新增属性无需改这里。
    return project->propertyValue(field);
}

QVariantMap UiViewModel::defaultProjectProperties() const
{
    QVariantMap values;
    const QJsonObject schema = ls::Project::propertySchema();
    const QJsonArray fields = schema.value(QStringLiteral("fields")).toArray();
    for (const QJsonValue &value : fields) {
        const QJsonObject field = value.toObject();
        const QString key = field.value(QStringLiteral("key")).toString();
        if (key.isEmpty())
            continue;
        // 只读字段（创建时间、更新时间）由系统维护，新建时不填默认值。
        if (ls::Project::isReadonlyProperty(key))
            continue;
        QString text = field.value(QStringLiteral("default")).toString();
        if (text == QStringLiteral("@now"))
            text = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        values.insert(key, text);
    }
    return values;
}

bool UiViewModel::setProjectProperties(const QVariantMap &changes)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改项目属性"));
        return false;
    }
    if (!m_app.project())
        return false;
    m_app.setProjectProperties(changes);
    // 通知界面：项目卡片的属性行立刻按新值刷新。
    refreshProjectInfo();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

QVariantMap UiViewModel::redundancySettings() const
{
    // 热备参数来自程序配置文件：与具体项目无关，一台机器一份。
    const ls::RedundancySettings &settings = m_app.settings().redundancy;
    QVariantMap map;
    map.insert(QStringLiteral("enabled"), settings.enabled);
    map.insert(QStringLiteral("mode"), settings.mode);
    map.insert(QStringLiteral("nodeId"), settings.nodeId);
    map.insert(QStringLiteral("priority"), settings.priority);
    map.insert(QStringLiteral("listenIp"), settings.listenIp);
    map.insert(QStringLiteral("listenPort"), static_cast<int>(settings.listenPort));
    map.insert(QStringLiteral("peerIp"), settings.peerIp);
    map.insert(QStringLiteral("peerPort"), static_cast<int>(settings.peerPort));
    // 任期号由协议维护（接管时 +1），界面只读不写。
    map.insert(QStringLiteral("epoch"), settings.epoch);
    map.insert(QStringLiteral("lostThreshold"), settings.lostThreshold);
    map.insert(QStringLiteral("configPath"), m_app.settings().filePath);
    return map;
}

bool UiViewModel::setRedundancySettings(const QVariantMap &changes)
{
    ls::RedundancySettings settings = m_app.settings().redundancy;
    settings.enabled = changes.value(QStringLiteral("enabled"), settings.enabled).toBool();
    const QString mode = changes.value(QStringLiteral("mode"), settings.mode).toString();
    settings.mode = (mode == QStringLiteral("slave")) ? QStringLiteral("slave")
                                                     : QStringLiteral("master");
    const QString nodeId = changes.value(QStringLiteral("nodeId"), settings.nodeId)
                                .toString().trimmed();
    if (!nodeId.isEmpty())
        settings.nodeId = nodeId;
    settings.priority = qBound(1, changes.value(QStringLiteral("priority"), settings.priority).toInt(), 99);
    settings.listenIp = changes.value(QStringLiteral("listenIp"), settings.listenIp)
                            .toString().trimmed();
    settings.listenPort = static_cast<quint16>(
        qBound(1, changes.value(QStringLiteral("listenPort"), int(settings.listenPort)).toInt(), 65535));
    settings.peerIp = changes.value(QStringLiteral("peerIp"), settings.peerIp)
                          .toString().trimmed();
    settings.peerPort = static_cast<quint16>(
        qBound(1, changes.value(QStringLiteral("peerPort"), int(settings.peerPort)).toInt(), 65535));
    // 判定主机失联的阈值（心跳每秒一次，这里是连续丢失的次数）。
    settings.lostThreshold = qBound(
        1, changes.value(QStringLiteral("lostThreshold"), settings.lostThreshold).toInt(), 600);
    // 任期号不在这里改：由协议在接管时递增，界面提交的设置保留当前任期。

    QString error;
    if (!m_app.applyRedundancySettings(settings, &error)) {
        setError(error);
        return false;
    }
    // 写入程序配置文件：下次启动按同样的模式与监听地址进入。
    ls::ShowSettings saved = m_app.settings();
    saved.redundancy = settings;
    if (!saved.save(QString(), &error)) {
        setError(error);
        return false;
    }
    emit statusChanged();
    return true;
}

QString UiViewModel::redundancyStatus() const
{
    return m_app.redundancyStatus();
}

QString UiViewModel::redundancyConfigPath() const
{
    return m_app.settings().filePath;
}

QVariantList UiViewModel::gatewayConfigs() const
{
    QVariantList configs;
    const ls::Project *project = m_app.project();
    if (!project)
        return configs;
    for (const ls::GatewaySpec &gateway : project->gateways)
        configs.append(gatewayConfigMap(gateway));
    return configs;
}

bool UiViewModel::applyGatewayConfigs(const QVariantList &gateways)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改网关配置"));
        return false;
    }
    if (!m_app.project()) {
        setError(QStringLiteral("没有可编辑的项目"));
        return false;
    }

    // 以现有网关为基础，保留点表、下联端口等未在界面上编辑的配置。
    QHash<QString, ls::GatewaySpec> existing;
    for (const ls::GatewaySpec &gateway : m_app.project()->gateways)
        existing.insert(gateway.id, gateway);

    QList<ls::GatewaySpec> specs;
    for (const QVariant &entry : gateways) {
        const QVariantMap map = entry.toMap();
        ls::GatewaySpec spec;
        spec.id = map.value(QStringLiteral("id")).toString();
        if (spec.id.isEmpty())
            spec.id = uniqueGatewayId(existing);
        spec.name = map.value(QStringLiteral("name")).toString().trimmed();
        if (spec.name.isEmpty())
            spec.name = spec.id;
        spec.number = map.value(QStringLiteral("number"), 1).toInt();
        spec.enabled = map.value(QStringLiteral("enabled"), true).toBool();
        spec.protocol = map.value(QStringLiteral("protocol"),
                                  QStringLiteral("Modbus TCP")).toString();
        if (spec.protocol.isEmpty())
            spec.protocol = QStringLiteral("Modbus TCP");
        spec.uplinkType = map.value(QStringLiteral("uplinkType")).toString();
        if (spec.uplinkType.isEmpty())
            spec.uplinkType = spec.protocol;

        QVariantMap params;
        params.insert(QStringLiteral("host"), map.value(QStringLiteral("host")).toString());
        params.insert(QStringLiteral("port"), map.value(QStringLiteral("port")).toInt());
        params.insert(QStringLiteral("username"), map.value(QStringLiteral("username")).toString());
        params.insert(QStringLiteral("password"), map.value(QStringLiteral("password")).toString());
        params.insert(QStringLiteral("topic"), map.value(QStringLiteral("topic")).toString());
        spec.uplinkParams.insert(spec.uplinkType, params);

        // 沿用原有网关的点表与下联端口配置。
        const auto it = existing.constFind(spec.id);
        if (it != existing.constEnd()) {
            spec.table = it->table;
            spec.downlinkPorts = it->downlinkPorts;
            spec.pointTablePlugins = it->pointTablePlugins;
        }
        specs.append(spec);
    }

    QString error;
    if (!m_app.applyGateways(specs, &error)) {
        setError(error);
        return false;
    }
    refreshProjectInfo();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

QString UiViewModel::uniqueGatewayId(const QHash<QString, ls::GatewaySpec> &existing) const
{
    int index = existing.size() + 1;
    QString id = QStringLiteral("gw-%1").arg(index);
    while (existing.contains(id)) {
        ++index;
        id = QStringLiteral("gw-%1").arg(index);
    }
    return id;
}

bool UiViewModel::setQueueColor(const QString &queueId, const QString &color)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改队列颜色"));
        return false;
    }
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue)
        return false;
    queue->setColor(ls::colorFromString(color, queue->color()));
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::setQueueGateway(const QString &queueId, const QString &gatewayId)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改队列网关"));
        return false;
    }
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue)
        return false;
    // 关联的网关必须是项目里已有的网关；传空表示用项目默认网关。
    if (!gatewayId.isEmpty()) {
        if (!m_app.project()) {
            setError(QStringLiteral("项目未加载，不能关联网关"));
            return false;
        }
        bool found = false;
        for (const ls::GatewaySpec &spec : m_app.project()->gateways) {
            if (spec.id == gatewayId) {
                found = true;
                break;
            }
        }
        if (!found) {
            setError(QStringLiteral("网关不存在: ") + gatewayId);
            return false;
        }
    }
    queue->setGatewayId(gatewayId);
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

QVariantList UiViewModel::queueEvents(const QString &queueId) const
{
    QVariantList events;
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue)
        return events;
    const double pixelsPerMinute = m_timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
    for (ls::IEvent *event : queue->events())
        events.append(eventToMap(event, pixelsPerMinute));
    return events;
}

bool UiViewModel::setQueueEnabled(const QString &queueId, bool enabled)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改队列使能状态"));
        return false;
    }
    if (!m_app.findQueueObject(queueId))
        return false;
    m_app.setQueueEnabled(queueId, enabled);
    // 队列线程异步生效，这里先同步界面，避免开关回弹。
    for (QVariant &item : m_queues) {
        QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == queueId) {
            map.insert(QStringLiteral("enabled"), enabled);
            item = map;
        }
    }
    emit queuesChanged();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::setQueueName(const QString &queueId, const QString &name)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改队列名称"));
        return false;
    }
    if (!m_app.findQueueObject(queueId) || name.trimmed().isEmpty())
        return false;
    m_app.setQueueName(queueId, name);
    // 队列线程异步生效，这里先同步界面，避免输入框回弹。
    for (QVariant &item : m_queues) {
        QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == queueId) {
            map.insert(QStringLiteral("name"), name.trimmed());
            item = map;
        }
    }
    emit queuesChanged();
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::copyQueue(const QString &queueId)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能复制队列"));
        return false;
    }
    ls::IQueue *source = m_app.findQueueObject(queueId);
    if (!source) {
        setError(QStringLiteral("队列不存在: ") + queueId);
        return false;
    }

    auto queue = ls::ShowTypeRegistry::instance().createQueue(source->typeId());
    if (!queue) {
        setError(QStringLiteral("队列创建失败: ") + source->typeId());
        return false;
    }
    const QString newId = uniqueQueueId();
    const QString newName = source->name() + QStringLiteral("副本");
    queue->setId(newId);
    queue->setName(newName);
    ls::UiVisualSpec ui = source->uiSnapshot();
    ui.id = newId;
    ui.name = newName;
    queue->setUiSpec(ui);
    queue->setEnabled(source->enabled());

    // 复制队列内的事件：保留时间、触发内容与使能状态，事件 id 重新分配。
    for (ls::IEvent *event : source->events()) {
        if (!event)
            continue;
        auto copy = ls::ShowTypeRegistry::instance().createEvent(event->typeId());
        if (!copy)
            continue;
        const QString eventId = uniqueEventId(cardIdOf(event->typeId()));
        ls::UiVisualSpec eventUi = event->uiSnapshot();
        eventUi.id = eventId;
        copy->setUiSpec(eventUi);
        copy->setId(eventId);
        copy->setName(event->name());
        copy->setColor(event->color());
        copy->setTriggerTimeMs(event->triggerTimeMs());
        copy->setPayload(event->payload());
        copy->setEnabled(event->enabled());
        if (queue->addEvent(copy.get()) != ls::Ok)
            continue; // 加入失败：所有权仍在本对象，析构自动回收
        copy.release();
    }

    QString error;
    if (!m_app.addQueue(std::move(queue), &error)) {
        setError(error);
        return false;
    }
    refreshAll();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

QString UiViewModel::typeDisplayName(const QString &typeId) const
{
    const ls::ShowTypeDescriptor descriptor =
        ls::ShowTypeRegistry::instance().descriptor(typeId);
    return descriptor.valid() ? descriptor.name : typeId;
}

QVariantMap UiViewModel::zoomRange() const
{
    QVariantMap range;
    range.insert(QStringLiteral("min"), ls::kMinTimelineZoom);
    range.insert(QStringLiteral("max"), ls::kMaxTimelineZoom);
    return range;
}

bool UiViewModel::setZoom(double zoom)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能调整缩放"));
        return false;
    }
    m_app.timeline()->setZoom(zoom);
    refreshTimeline();
    refreshQueues();
    return true;
}

bool UiViewModel::setTimelineMode(const QString &mode)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能切换时间制"));
        return false;
    }
    bool ok = false;
    const ls::TimelineMode parsed = ls::timelineModeFromString(mode, &ok);
    if (!ok) {
        setError(QStringLiteral("未知时间制: ") + mode);
        return false;
    }
    m_app.timeline()->setMode(parsed);
    refreshTimeline();
    refreshQueues();
    return true;
}

bool UiViewModel::setWindowStartMs(double ms)
{
    m_app.timeline()->setWindowStartMs(static_cast<qint64>(ms));
    refreshTimeline();
    refreshQueues();
    return true;
}

QStringList UiViewModel::timelineModes() const
{
    return { QStringLiteral("24h"), QStringLiteral("12h"), QStringLiteral("6h"),
             QStringLiteral("3h"), QStringLiteral("1h") };
}

QString UiViewModel::formatTime(double ms) const
{
    const qint64 clamped = qBound<qint64>(qint64(0), static_cast<qint64>(ms), qint64(86399999));
    const QTime time = QTime::fromMSecsSinceStartOfDay(static_cast<int>(clamped));
    const bool twelveHour = m_app.project()
                            && m_app.project()->meta.timeFormat == QStringLiteral("12h");
    if (twelveHour)
        return time.toString(QStringLiteral("hh:mm:ss.zzz AP"));
    return time.toString(QStringLiteral("HH:mm:ss.zzz"));
}

qint64 UiViewModel::parseTimeText(const QString &text) const
{
    // 解析时间文本（HH:mm:ss 或 12 小时制）：返回当天 0 点起的毫秒，解析不了返回 -1。
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    static const QStringList formats = {
        QStringLiteral("HH:mm:ss"), QStringLiteral("HH:mm:ss.zzz"),
        QStringLiteral("h:mm:ss AP"), QStringLiteral("hh:mm:ss AP"),
        QStringLiteral("HH:mm"), QStringLiteral("h:mm AP")
    };
    for (const QString &format : formats) {
        const QTime time = QTime::fromString(trimmed, format);
        if (time.isValid())
            return time.msecsSinceStartOfDay();
    }
    return -1;
}

double UiViewModel::wallClockMs() const
{
    // 系统当前时刻（当日 0 点起的毫秒数）：与演出时钟无关，界面上的当前时间始终按它刷新。
    return QTime::currentTime().msecsSinceStartOfDay();
}

QString UiViewModel::formatWallClock() const
{
    return formatTime(wallClockMs());
}

QString UiViewModel::cardIdOf(const QString &typeId) const
{
    // 卡片 id 由事件插件按 guid 配置（defaultEventUi 的 id 字段）；
    // 内置类型没有单独配置，直接用类型 id。
    const ls::ShowTypeDescriptor descriptor = ls::ShowTypeRegistry::instance().descriptor(typeId);
    const QString cardId = descriptor.eventUi.id;
    return cardId.isEmpty() ? typeId : cardId;
}

QString UiViewModel::uniqueEventId(const QString &cardId) const
{
    // 事件 id 用标准全局唯一 ID（UUID）：直接生成即可，
    // 不需要统计已有事件，也不会与别的项目/别的卡片重复。
    Q_UNUSED(cardId)
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString UiViewModel::uniqueQueueId() const
{
    int index = static_cast<int>(m_app.queues().size()) + 1;
    QString id = QStringLiteral("q-%1").arg(index);
    while (m_app.findQueueObject(id) || (m_app.project() && m_app.project()->findQueue(id))) {
        ++index;
        id = QStringLiteral("q-%1").arg(index);
    }
    return id;
}

bool UiViewModel::addQueue(const QString &typeId)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能新增队列"));
        return false;
    }
    const ls::ShowTypeDescriptor descriptor = ls::ShowTypeRegistry::instance().descriptor(typeId);
    if (!descriptor.valid()) {
        setError(QStringLiteral("队列类型未注册: ") + typeId);
        return false;
    }
    if (!m_app.project()) {
        setError(QStringLiteral("没有可编辑的项目"));
        return false;
    }

    auto queue = ls::ShowTypeRegistry::instance().createQueue(typeId);
    if (!queue) {
        setError(QStringLiteral("队列创建失败: ") + typeId);
        return false;
    }
    const QString id = uniqueQueueId();
    queue->setId(id);
    queue->setName(descriptor.name);
    // 新建队列的轨道宽度默认取当前时间轴可视宽度（像素比例一致），
    // 保证可视窗口内的全部事件都在轨道上可见；用户可在队列属性窗口中再调整。
    ls::UiVisualSpec queueUi = descriptor.queueUi;
    const double timelineWidth = m_timeline.value(QStringLiteral("contentWidthPx")).toDouble();
    queueUi.sizePx.setWidth(qBound(240.0, timelineWidth > 0.0 ? timelineWidth : 1200.0, 20000.0));
    queue->setUiSpec(queueUi);
    QString error;
    if (!m_app.addQueue(std::move(queue), &error)) {
        setError(error);
        return false;
    }
    refreshAll();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::removeQueue(const QString &queueId)
{
    QString error;
    if (!m_app.removeQueue(queueId, &error)) {
        setError(error);
        return false;
    }
    refreshAll();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::moveQueue(const QString &queueId, int delta)
{
    QString error;
    if (!m_app.moveQueue(queueId, delta, &error)) {
        setError(error);
        return false;
    }
    refreshAll();
    return true;
}

bool UiViewModel::setQueueWidth(const QString &queueId, double widthPx)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改轨道宽度"));
        return false;
    }
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue) {
        setError(QStringLiteral("队列不存在: ") + queueId);
        return false;
    }
    if (qIsNaN(widthPx)) {
        setError(QStringLiteral("轨道宽度必须是数字"));
        return false;
    }
    ls::UiVisualSpec ui = queue->uiSnapshot();
    ui.sizePx.setWidth(qBound(240.0, widthPx, 20000.0));
    queue->setUiSpec(ui);
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::canAddEvent(const QString &queueId, const QString &typeId) const
{
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    return queue && !running()
        && ls::ShowTypeRegistry::instance().isCompatible(queue->typeId(), typeId);
}

bool UiViewModel::addEvent(const QString &queueId, const QString &typeId, double timeMs)
{
    if (!canAddEvent(queueId, typeId)) {
        setError(QStringLiteral("事件类型与队列不兼容或演出正在运行"));
        return false;
    }
    auto event = ls::ShowTypeRegistry::instance().createEvent(typeId);
    if (!event) {
        setError(QStringLiteral("事件类型未注册: ") + typeId);
        return false;
    }
    const QString id = uniqueEventId(cardIdOf(typeId));
    const ls::ShowTypeDescriptor descriptor = ls::ShowTypeRegistry::instance().descriptor(typeId);
    ls::UiVisualSpec ui = descriptor.eventUi;
    ui.id = id;
    ui.name = ui.name.isEmpty() ? typeId : ui.name;
    event->setUiSpec(ui);
    event->setId(id);
    event->setName(ui.name);
    event->setTriggerTimeMs(qMax<qint64>(qint64(0), static_cast<qint64>(timeMs)));
    // 触发内容用事件对象里已有的默认值（createEvent 已按类型与协议预置好），
    // 这里不再用类型默认 payload 覆盖，否则会把方法与参数清空。

    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (queue->addEvent(event.get()) != ls::Ok) {
        setError(QStringLiteral("事件加入队列失败"));
        return false;
    }
    event.release();
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

bool UiViewModel::copyEvent(const QString &queueId, const QString &eventId)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能复制事件"));
        return false;
    }
    ls::IEvent *source = findEvent(queueId, eventId);
    if (!source) {
        setError(QStringLiteral("事件不存在: ") + eventId);
        return false;
    }
    auto event = ls::ShowTypeRegistry::instance().createEvent(source->typeId());
    if (!event) {
        setError(QStringLiteral("事件类型未注册: ") + source->typeId());
        return false;
    }
    const QString id = uniqueEventId(cardIdOf(source->typeId()));
    const QString name = source->name() + QStringLiteral(" 副本");
    ls::UiVisualSpec ui = source->uiSnapshot();
    ui.id = id;
    ui.name = name;
    event->setUiSpec(ui);
    event->setId(id);
    event->setName(name);
    event->setColor(source->color());
    event->setTriggerTimeMs(source->triggerTimeMs());
    event->setPayload(source->payload());
    event->setEnabled(source->enabled());
    event->setTriggerable(source->triggerable());

    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue || queue->addEvent(event.get()) != ls::Ok) {
        setError(QStringLiteral("事件加入队列失败"));
        return false;
    }
    event.release();
    refreshQueues();
    return true;
}

ls::IEvent *UiViewModel::findEvent(const QString &queueId, const QString &eventId) const
{
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    return queue ? queue->findEvent(eventId) : nullptr;
}

bool UiViewModel::removeEvent(const QString &queueId, const QString &eventId)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能删除事件"));
        return false;
    }
    ls::IQueue *queue = m_app.findQueueObject(queueId);
    if (!queue || !queue->removeEvent(eventId)) {
        setError(QStringLiteral("事件不存在: ") + eventId);
        return false;
    }
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}

QVariantList UiViewModel::eventFields(const QString &queueId, const QString &eventId) const
{
    // 事件属性页字段按「当前事件」生成：
    //  1) 事件类型 schema 里的自身属性（颜色不在页面上显示）；
    //  2) 事件方法（payload）里实际用到的属性：方法 / 方法槽 / 延时；
    //  3) 事件标识：事件 ID 与类型（只读）。
    // 触发时间是事件的关键信息，放在第一个字段。
    // 字段按 {key, label, type, options} 输出，属性页与项目属性页用同一套渲染。
    ls::IEvent *event = findEvent(queueId, eventId);
    const QString typeId = event ? event->typeId() : QString();
    const ls::ShowTypeDescriptor descriptor = ls::ShowTypeRegistry::instance().descriptor(typeId);
    QStringList keys;
    const QJsonArray schemaFields = descriptor.propertySchema.value(QStringLiteral("fields")).toArray();
    for (const QJsonValue &value : schemaFields) {
        const QString key = value.toString();
        if (key.isEmpty() || key == QStringLiteral("color"))
            continue;
        // 触发时间排最前：它决定事件何时触发。
        if (key == QStringLiteral("timeMs"))
            keys.prepend(key);
        else
            keys.append(key);
    }
    if (keys.isEmpty())
        keys = { QStringLiteral("timeMs"), QStringLiteral("name") };
    // 事件方法相关属性：只有事件真的用到时才列出来。
    ls::EventMethodSpec methodSpec;
    if (event) {
        const ls::EventPayload payload = event->payload();
        if (!payload.method.isEmpty()) {
            // 使用者只关心用哪种协议（Modbus / ArtNet / 通用），不关心内部方法名。
            keys.append(QStringLiteral("protocol"));
            // 方法参数（协议级配置，如 Modbus 起始地址、寄存器数据）：
            // 按方法表里的参数 schema 列出，值取自事件 payload 的参数。
            methodSpec = ls::EventMethodRegistry::instance().find(typeId, payload.method);
            for (auto it = methodSpec.params.cbegin(); it != methodSpec.params.cend(); ++it)
                keys.append(QStringLiteral("params.%1").arg(it.key()));
        }
        // 方法槽是内部细节（执行时按槽位定位方法），使用者不需要知道，不显示。
        if (payload.delayMs != 0)
            keys.append(QStringLiteral("delayMs"));
    }
    QVariantList fields;
    for (const QString &key : keys) {
        QVariantMap field;
        field.insert(QStringLiteral("key"), key);
        QString label = eventFieldLabel(key);
        QString fieldType = key == QStringLiteral("timeMs") ? QStringLiteral("time")
                                                            : QStringLiteral("text");
        QVariantList options;
        QString placeholder;
        if (key == QStringLiteral("protocol")) {
            // 协议由程序配置统一决定：只读显示，不能逐事件另选。
            fieldType = QStringLiteral("readonly");
        }
        if (key.startsWith(QStringLiteral("params."))) {
            // 参数显示名与取值约束由方法定义给出（插件按协议写）：
            // choice=枚举选择，int/number=数值输入（按 min/max 校验），readonly=只读。
            const QString paramName = key.mid(7);
            const QVariantMap paramDef = methodSpec.params.value(paramName).toMap();
            const QString paramLabel = paramDef.value(QStringLiteral("label")).toString();
            label = paramLabel.isEmpty() ? eventFieldLabel(paramName) : paramLabel;
            const QString paramType = paramDef.value(QStringLiteral("type")).toString();
            if (paramType == QStringLiteral("choice")) {
                fieldType = QStringLiteral("choice");
                options = paramDef.value(QStringLiteral("options")).toList();
            } else if (paramType == QStringLiteral("readonly")) {
                fieldType = QStringLiteral("readonly");
            }
            if (paramDef.value(QStringLiteral("format")).toString() == QStringLiteral("hex"))
                placeholder = QStringLiteral("十六进制");
        }
        field.insert(QStringLiteral("label"), label);
        // 触发时间按时间轴时刻填写：输入框给出 HH:mm:ss 占位提示。
        field.insert(QStringLiteral("type"), fieldType);
        field.insert(QStringLiteral("options"), options);
        field.insert(QStringLiteral("placeholder"), placeholder);
        fields.append(field);
    }
    // 事件标识（GUID 与事件类型）不在字段列表里：属性页把它们放在顶部，
    // 与「使能」「可触发」各占一行（页面单独渲染）。
    return fields;
}

QVariant UiViewModel::eventProperty(const QString &queueId, const QString &eventId,
                                    const QString &field) const
{
    ls::IEvent *event = findEvent(queueId, eventId);
    if (!event)
        return QVariant();

    if (field == QStringLiteral("id")) return event->id();
    if (field == QStringLiteral("name")) return event->name();
    if (field == QStringLiteral("typeId")) return event->typeId();
    if (field == QStringLiteral("color")) return event->color().name();
    if (field == QStringLiteral("timeMs")) return event->triggerTimeMs();
    if (field == QStringLiteral("enabled")) return event->enabled();
    if (field == QStringLiteral("triggerable")) return event->triggerable();
    // 协议：内部方法名对外的叫法（使用者选协议，不看方法名）。
    if (field == QStringLiteral("protocol"))
        return protocolOfMethod(event->payload().method);

    const QVariantMap payload = eventPayloadFields(event->payload());
    if (payload.contains(field))
        return payload.value(field);

    // 方法参数（协议级配置）：从 payload.params 里取。
    if (field.startsWith(QStringLiteral("params."))) {
        const QString paramName = field.mid(7);
        const QVariant value = event->payload().params.value(paramName);
        const ls::EventMethodSpec spec = ls::EventMethodRegistry::instance()
                                             .find(event->typeId(), event->payload().method);
        const QVariantMap paramDef = spec.params.value(paramName).toMap();
        if (paramDef.value(QStringLiteral("format")).toString() == QStringLiteral("hex"))
            return hexTextOf(value, paramDef.value(QStringLiteral("bytes"), 2).toInt());
        return value;
    }

    const QVariantMap ui = event->uiSnapshot().toJson().toVariantMap();
    return ui.value(field);
}

bool UiViewModel::setEventProperties(const QString &queueId, const QString &eventId,
                                     const QVariantMap &changes)
{
    if (running()) {
        setError(QStringLiteral("演出运行中不能修改事件"));
        return false;
    }
    ls::IEvent *event = findEvent(queueId, eventId);
    if (!event) {
        setError(QStringLiteral("事件不存在: ") + eventId);
        return false;
    }

    QJsonObject uiObject = event->uiSnapshot().toJson();
    ls::EventPayload payload = event->payload();
    bool payloadChanged = false;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const QString &key = it.key();
        const QVariant value = it.value();
        if (key == QStringLiteral("id")) {
            event->setId(value.toString());
        } else if (key == QStringLiteral("name")) {
            event->setName(value.toString());
        } else if (key == QStringLiteral("color")) {
            event->setColor(QColor(value.toString()));
        } else if (key == QStringLiteral("timeMs")) {
            qint64 ms = static_cast<qint64>(value.toDouble());
            // 开了「事件限制在表演时间内」：写回的时间必须落在表演区间内。
            if (m_app.project() && m_app.project()->meta.constrainEventsToShowWindow
                    && m_app.project()->meta.showStartMs >= 0
                    && m_app.project()->meta.showEndMs > m_app.project()->meta.showStartMs) {
                const qint64 span = m_app.project()->meta.showEndMs
                        - m_app.project()->meta.showStartMs;
                ms = qBound<qint64>(0, ms, span);
            }
            event->setTriggerTimeMs(ms);
        } else if (key == QStringLiteral("enabled")) {
            event->setEnabled(value.toBool());
        } else if (key == QStringLiteral("triggerable")) {
            event->setTriggerable(value.toBool());
        } else if (key == QStringLiteral("targetPoint")) {
            payload.targetPoint = value.toString();
            payloadChanged = true;
        } else if (key == QStringLiteral("action")) {
            bool ok = false;
            payload.action = ls::pointActionFromString(value.toString(), &ok);
            payloadChanged = true;
        } else if (key == QStringLiteral("value")) {
            payload.value = value;
            payloadChanged = true;
        } else if (key == QStringLiteral("protocol")) {
            // 协议由程序配置统一决定，不允许逐事件另选：这里按统一协议纠正。
            payload.method = ls::EventMethodRegistry::instance().eventProtocol();
            payload.methodSlot = ls::EventMethodRegistry::instance()
                                     .slotOf(event->typeId(), payload.method);
            payloadChanged = true;
        } else if (key == QStringLiteral("methodSlot")) {
            payload.methodSlot = value.toInt();
            payloadChanged = true;
        } else if (key == QStringLiteral("delayMs")) {
            payload.delayMs = value.toInt();
            payloadChanged = true;
        } else if (key.startsWith(QStringLiteral("params."))) {
            // 方法参数（协议级配置）：按方法参数 schema 校验后存。
            const QString paramName = key.mid(7);
            const ls::EventMethodSpec spec = ls::EventMethodRegistry::instance()
                                                 .find(event->typeId(), payload.method);
            const QVariantMap paramDef = spec.params.value(paramName).toMap();
            const QString paramType = paramDef.value(QStringLiteral("type")).toString();
            if (paramType == QStringLiteral("choice")) {
                // 枚举参数：值必须是选项之一（选项里的值就是写进寄存器的实际值）。
                bool matched = false;
                const QVariantList options = paramDef.value(QStringLiteral("options")).toList();
                for (const QVariant &option : options) {
                    const QVariantMap item = option.toMap();
                    if (item.value(QStringLiteral("value")).toString()
                        == value.toString()) {
                        payload.params.insert(paramName, item.value(QStringLiteral("value")));
                        matched = true;
                        break;
                    }
                }
                if (!matched)
                    continue;
            } else if (paramDef.value(QStringLiteral("format")).toString()
                       == QStringLiteral("hex")) {
                // 协议字段按十六进制填写：解析后存数值（发报文用数值）。
                int number = 0;
                if (!parseHexText(value.toString(), &number))
                    continue;
                payload.params.insert(paramName, number);
            } else if (paramType == QStringLiteral("int")
                       || paramType == QStringLiteral("number")) {
                bool ok = false;
                const double number = value.toString().toDouble(&ok);
                if (!ok)
                    continue;
                const double minValue = paramDef.value(QStringLiteral("min")).toDouble();
                const double maxValue = paramDef.value(QStringLiteral("max")).toDouble();
                if (number < minValue || number > maxValue)
                    continue;
                payload.params.insert(paramName,
                                     paramType == QStringLiteral("int")
                                         ? QVariant(qRound(number))
                                         : QVariant(number));
            } else {
                payload.params.insert(paramName, value);
            }
            payloadChanged = true;
        } else {
            uiObject.insert(key, QJsonValue::fromVariant(value));
        }
    }
    if (payloadChanged)
        event->setPayload(payload);

    uiObject.insert(QStringLiteral("id"), event->id());
    uiObject.insert(QStringLiteral("name"), event->name());
    uiObject.insert(QStringLiteral("color"), ls::colorToString(event->color()));
    uiObject.insert(QStringLiteral("typeId"), event->typeId());
    event->setUiSpec(ls::UiVisualSpec::fromJson(uiObject));
    refreshQueues();
        markProjectDirty();   // 有改动：稍后自动保存
    return true;
}
