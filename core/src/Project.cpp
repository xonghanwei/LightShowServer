#include "lightshow/Project.h"

#include "lightshow/ProjectCrypto.h"

#include "lightshow/Registry.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>

namespace ls {
namespace {

/** 项目时间（创建/更新时间）在界面与文件里的统一文本格式。 */
const QString kDateTimeFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss");

/** 开始/结束表演时间：当日 0 点起的毫秒与 "HH:mm:ss" 文本互转。 */
QString showTimeText(qint64 ms)
{
    if (ms < 0)
        return QString();
    const qint64 dayMs = ms % 86400000;
    return QTime::fromMSecsSinceStartOfDay(static_cast<int>(dayMs))
        .toString(QStringLiteral("HH:mm:ss"));
}

qint64 showTimeFromText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return -1;
    const QTime time = QTime::fromString(trimmed, QStringLiteral("HH:mm:ss"));
    if (!time.isValid())
        return -1;
    return time.msecsSinceStartOfDay();
}

void readPluginConfig(const QJsonObject &obj, PluginConfigData *config){
    if (!config)
        return;
    const QJsonObject pluginsObj = obj.value(QStringLiteral("plugins")).toObject();
    const auto readList = [&pluginsObj](const QString &key, QStringList *out) {
        const QJsonValue value = pluginsObj.value(key);
        if (!value.isArray())
            return;
        for (const QJsonValue &item : value.toArray())
            out->append(item.toString());
    };
    if (pluginsObj.contains(QStringLiteral("pointTableSearchPaths")))
        readList(QStringLiteral("pointTableSearchPaths"), &config->pointTableSearchPaths);
    else
        readList(QStringLiteral("searchPaths"), &config->pointTableSearchPaths); // 兼容旧键
    readList(QStringLiteral("eventSearchPaths"), &config->eventSearchPaths);
    readList(QStringLiteral("queueSearchPaths"), &config->queueSearchPaths);
    readList(QStringLiteral("eventPlugins"), &config->eventPlugins);
    readList(QStringLiteral("queuePlugins"), &config->queuePlugins);
}

} // namespace

Project::Project(QObject *parent)
    : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(kProjectTimerIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &Project::onTimeout);
    ui.elementType = QStringLiteral("project");
    ui.typeId = QStringLiteral("project");
    ui.color = QColor("#1565C0");
    ui.background = QColor("#FFFFFF");
    ui.borderColor = QColor("#E0E0E0");
    ui.textColor = QColor("#222222");
    ui.sizePx = QSizeF(320.0, 160.0);
    ui.radiusPx = 4;
    ui.fontSize = 12;
}

void Project::setTimerIntervalMs(int ms)
{
    m_timer.setInterval(qMax(1, ms));
}

void Project::bindClock(ClockController *controller)
{
    m_clock = controller;
    syncTime(currentMs());
}

void Project::syncTime(qint64 ms)
{
    m_offsetMs = qMax<qint64>(0, ms);
    m_prevMs = m_offsetMs;
    m_elapsed.restart();
}

qint64 Project::currentMs() const
{
    if (m_clock)
        return m_clock->currentMs();
    return ownCurrentMs();
}

qint64 Project::ownCurrentMs() const
{
    // 定时器未运行时时间冻结在停止那一刻，重新开始从这里继续。
    if (!m_timer.isActive())
        return m_offsetMs;
    return m_offsetMs + m_elapsed.elapsed();
}

void Project::startTimer()
{
    if (m_timer.isActive())
        return;
    // 开始只是状态触发：从当前时刻继续，不回到开头。
    // （开演前 ShowApplication 已把时钟对齐到表演开始时间，这里接着走的就是那一刻。）
    m_offsetMs = currentMs();
    m_elapsed.restart();
    m_prevMs = m_offsetMs;
    m_timer.start();
    emit showStarted();
}

void Project::stopTimer()
{
    if (!m_timer.isActive())
        return;
    m_offsetMs = currentMs();
    m_timer.stop();
    emit showStopped();
}

void Project::onTimeout()
{
    const qint64 now = currentMs();
    emit timeTick(now, m_prevMs);
    m_prevMs = now;
}

IQueue *Project::findQueue(const QString &id) const
{
    for (const auto &queue : queues) {
        if (queue && queue->id() == id)
            return queue.get();
    }
    return nullptr;
}

const GatewaySpec *Project::findGateway(const QString &id) const
{
    for (const GatewaySpec &gateway : gateways) {
        if (gateway.id == id)
            return &gateway;
    }
    return nullptr;
}

void Project::setUiSpec(const UiVisualSpec &spec)
{
    ui = spec;
}

UiVisualSpec Project::uiSnapshot() const
{
    UiVisualSpec result = ui;
    result.elementType = QStringLiteral("project");
    result.typeId = QStringLiteral("project");
    result.id = meta.id;
    result.name = meta.name;
    return result;
}

QJsonObject Project::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("schema"), QStringLiteral("lightshow-project"));
    obj.insert(QStringLiteral("version"), 1);

    QJsonObject metaObj;
    metaObj.insert(QStringLiteral("id"), meta.id);
    metaObj.insert(QStringLiteral("name"), meta.name);
    metaObj.insert(QStringLiteral("durationMs"), static_cast<qint64>(meta.durationMs));
    metaObj.insert(QStringLiteral("timeFormat"), meta.timeFormat);
    metaObj.insert(QStringLiteral("configFile"), meta.configFile);
    if (meta.createdTime.isValid())
        metaObj.insert(QStringLiteral("createdTime"), meta.createdTime.toString(Qt::ISODate));
    if (meta.updatedTime.isValid())
        metaObj.insert(QStringLiteral("updatedTime"), meta.updatedTime.toString(Qt::ISODate));
    // 开始/结束表演时间按 HH:mm:ss 存储，未设置时不写入。
    if (meta.showStartMs >= 0)
        metaObj.insert(QStringLiteral("showStartTime"), showTimeText(meta.showStartMs));
    if (meta.showEndMs >= 0)
        metaObj.insert(QStringLiteral("showEndTime"), showTimeText(meta.showEndMs));
    metaObj.insert(QStringLiteral("constrainEventsToShowWindow"),
                   meta.constrainEventsToShowWindow);
    // 属性 schema 里新增的普通属性统一放在 properties 段。
    if (!meta.extraProperties.isEmpty()) {
        QJsonObject propsObj;
        for (auto it = meta.extraProperties.cbegin(); it != meta.extraProperties.cend(); ++it)
            propsObj.insert(it.key(), it.value());
        metaObj.insert(QStringLiteral("properties"), propsObj);
    }
    obj.insert(QStringLiteral("project"), metaObj);

    QJsonObject clockObj;
    clockObj.insert(QStringLiteral("source"), clock.source);
    clockObj.insert(QStringLiteral("externalSync"), clock.externalSync);
    obj.insert(QStringLiteral("clock"), clockObj);

    QJsonObject timelineObj = timeline.toJson();
    timelineObj.insert(QStringLiteral("durationMs"), static_cast<qint64>(timeline.durationMs));
    obj.insert(QStringLiteral("timeline"), timelineObj);

    QJsonObject pluginsObj;
    const auto writeList = [&pluginsObj](const QString &key, const QStringList &values) {
        if (!values.isEmpty())
            pluginsObj.insert(key, QJsonArray::fromStringList(values));
    };
    writeList(QStringLiteral("pointTableSearchPaths"), plugins.pointTableSearchPaths);
    writeList(QStringLiteral("eventSearchPaths"), plugins.eventSearchPaths);
    writeList(QStringLiteral("queueSearchPaths"), plugins.queueSearchPaths);
    writeList(QStringLiteral("eventPlugins"), plugins.eventPlugins);
    writeList(QStringLiteral("queuePlugins"), plugins.queuePlugins);
    obj.insert(QStringLiteral("plugins"), pluginsObj);

    QJsonArray gatewaysArray;
    for (const GatewaySpec &gateway : gateways)
        gatewaysArray.append(gateway.toJson());
    obj.insert(QStringLiteral("gateways"), gatewaysArray);

    QJsonArray queuesArray;
    for (const auto &queue : queues) {
        if (queue)
            queuesArray.append(queue->toJson());
    }
    obj.insert(QStringLiteral("queues"), queuesArray);
    obj.insert(QStringLiteral("ui"), uiSnapshot().toJson());

    QJsonObject redundancyObj;
    redundancyObj.insert(QStringLiteral("enabled"), redundancy.enabled);
    redundancyObj.insert(QStringLiteral("nodeId"), redundancy.nodeId);
    redundancyObj.insert(QStringLiteral("priority"), redundancy.priority);
    redundancyObj.insert(QStringLiteral("peer"), redundancy.peer);
    obj.insert(QStringLiteral("redundancy"), redundancyObj);
    return obj;
}

std::unique_ptr<Project> Project::fromJson(const QJsonObject &obj, QString *error,
                                           QStringList *skipped)
{
    if (obj.isEmpty() || obj.value(QStringLiteral("schema")).toString() != QStringLiteral("lightshow-project")) {
        if (error) *error = QStringLiteral("缺少 lightshow-project schema");
        return nullptr;
    }
    if (obj.value(QStringLiteral("version")).toInt(0) != 1) {
        if (error) *error = QStringLiteral("项目版本不支持");
        return nullptr;
    }

    auto project = std::make_unique<Project>();
    const QJsonObject metaObj = obj.value(QStringLiteral("project")).toObject();
    project->meta.id = metaObj.value(QStringLiteral("id")).toString();
    project->meta.name = metaObj.value(QStringLiteral("name")).toString();
    project->meta.durationMs = metaObj.value(QStringLiteral("durationMs")).toVariant().toLongLong();
    if (project->meta.durationMs <= 0)
        project->meta.durationMs = 86400000;
    project->meta.configFile = metaObj.value(QStringLiteral("configFile")).toString();
    project->meta.timeFormat = metaObj.value(QStringLiteral("timeFormat")).toString(QStringLiteral("24h"));
    if (project->meta.timeFormat != QStringLiteral("12h"))
        project->meta.timeFormat = QStringLiteral("24h");
    project->meta.createdTime = QDateTime::fromString(
        metaObj.value(QStringLiteral("createdTime")).toString(), Qt::ISODate);
    // 旧版本的项目文件没有创建时间，用原来的日期时间字段顶上。
    if (!project->meta.createdTime.isValid())
        project->meta.createdTime = QDateTime::fromString(
            metaObj.value(QStringLiteral("dateTime")).toString(), Qt::ISODate);
    project->meta.updatedTime = QDateTime::fromString(
        metaObj.value(QStringLiteral("updatedTime")).toString(), Qt::ISODate);
    project->meta.showStartMs = showTimeFromText(
        metaObj.value(QStringLiteral("showStartTime")).toString());
    project->meta.showEndMs = showTimeFromText(
        metaObj.value(QStringLiteral("showEndTime")).toString());
    project->meta.constrainEventsToShowWindow =
        metaObj.value(QStringLiteral("constrainEventsToShowWindow")).toBool(false);
    // 属性 schema 里新增的普通属性：读回后仍按属性名存取。
    const QJsonObject propsObj = metaObj.value(QStringLiteral("properties")).toObject();
    for (auto it = propsObj.begin(); it != propsObj.end(); ++it)
        project->meta.extraProperties.insert(it.key(), it.value().toString());
    project->ui = UiVisualSpec::fromJson(obj.value(QStringLiteral("ui")).toObject());
    project->ui = project->uiSnapshot();

    const QJsonObject clockObj = obj.value(QStringLiteral("clock")).toObject();
    project->clock.source = clockObj.value(QStringLiteral("source")).toString(QStringLiteral("internal"));
    project->clock.externalSync = clockObj.value(QStringLiteral("externalSync")).toBool(false);

    const QJsonObject timelineObj = obj.value(QStringLiteral("timeline")).toObject();
    project->timeline = TimelineConfig::fromJson(timelineObj);
    if (!timelineObj.contains(QStringLiteral("durationMs")))
        project->timeline.durationMs = project->meta.durationMs;
    project->timeline.windowStartMs = qBound<qint64>(
        0, project->timeline.windowStartMs,
        qMax<qint64>(0, project->timeline.durationMs - timelineModeSpanMs(project->timeline.mode)));

    readPluginConfig(obj, &project->plugins);
    const QJsonObject redundancyObj = obj.value(QStringLiteral("redundancy")).toObject();
    project->redundancy.enabled = redundancyObj.value(QStringLiteral("enabled")).toBool(false);
    project->redundancy.nodeId = redundancyObj.value(QStringLiteral("nodeId")).toString();
    project->redundancy.priority = redundancyObj.value(QStringLiteral("priority")).toInt(1);
    project->redundancy.peer = redundancyObj.value(QStringLiteral("peer")).toString();

    const QJsonArray gateways = obj.value(QStringLiteral("gateways")).toArray();
    for (const QJsonValue &value : gateways) {
        const GatewaySpec spec = GatewaySpec::fromJson(value.toObject());
        if (spec.id.isEmpty()) {
            if (error) *error = QStringLiteral("网关缺少 id");
            return nullptr;
        }
        project->gateways.append(spec);
    }

    const QJsonArray queues = obj.value(QStringLiteral("queues")).toArray();
    for (const QJsonValue &value : queues) {
        const QJsonObject queueObj = value.toObject();
        const QString type = queueObj.value(QStringLiteral("type")).toString();
        const QString queueId = queueObj.value(QStringLiteral("id")).toString();
        auto queue = ShowTypeRegistry::instance().createQueue(type);
        if (!queue) {
            // 队列类型来自插件且未加载：跳过这一条，项目其余内容照常可用。
            // 不能因为一条队列让整个项目打不开（否则用户看到的是完全空白的界面）。
            if (skipped)
                skipped->append(QStringLiteral("队列 %1（类型 %2）未注册，已跳过")
                                    .arg(queueId, type));
            continue;
        }
        if (!queue->fromJson(queueObj)) {
            if (skipped)
                skipped->append(QStringLiteral("队列 %1 配置无效，已跳过").arg(queueId));
            continue;
        }
        project->queues.push_back(std::move(queue));
    }

    return project;
}

QJsonObject Project::propertySchema()
{
    QJsonObject schema;
    schema.insert(QStringLiteral("schema"), QStringLiteral("lightshow-project-properties"));
    QJsonArray fields;

    // 每个字段都带默认值：新建项目时属性页与卡片一打开就有值可改。
    const auto addField = [&fields](const QString &key, const QString &label,
                                    const QString &type, const QString &defaultValue,
                                    const QJsonArray &options = QJsonArray()) {
        QJsonObject field;
        field.insert(QStringLiteral("key"), key);
        field.insert(QStringLiteral("label"), label);
        field.insert(QStringLiteral("type"), type);
        field.insert(QStringLiteral("default"), defaultValue);
        if (!options.isEmpty())
            field.insert(QStringLiteral("options"), options);
        fields.append(field);
    };
    const auto addOption = [](const QString &value, const QString &label) {
        QJsonObject option;
        option.insert(QStringLiteral("value"), value);
        option.insert(QStringLiteral("label"), label);
        return option;
    };

    // 只列项目自身的属性：UI 接口属性（颜色、边框等）不进入属性页。
    addField(QStringLiteral("name"), QStringLiteral("名称"), QStringLiteral("text"), QString());
    addField(QStringLiteral("timeFormat"), QStringLiteral("时间制"), QStringLiteral("choice"),
             QStringLiteral("24h"),
             QJsonArray{ addOption(QStringLiteral("24h"), QStringLiteral("24 小时制")),
                         addOption(QStringLiteral("12h"), QStringLiteral("12 小时制")) });
    // 创建时间与更新时间由系统维护：属性页只读显示，用户改不了。
    addField(QStringLiteral("createdTime"), QStringLiteral("创建时间"), QStringLiteral("readonly"),
             QString());
    addField(QStringLiteral("updatedTime"), QStringLiteral("更新时间"), QStringLiteral("readonly"),
             QString());
    addField(QStringLiteral("showStartTime"), QStringLiteral("开始表演时间"), QStringLiteral("time"),
             QStringLiteral("19:30:00"));
    addField(QStringLiteral("showEndTime"), QStringLiteral("结束表演时间"), QStringLiteral("time"),
             QStringLiteral("22:15:00"));
    // 事件是否受表演时间约束：默认不约束（事件可在 24 小时轴上自由摆放）。
    addField(QStringLiteral("constrainEventsToShowWindow"), QStringLiteral("限制在表演时间"),
             QStringLiteral("check"), QStringLiteral("false"));
    schema.insert(QStringLiteral("fields"), fields);
    return schema;
}

QString Project::propertyValue(const QString &key) const
{
    if (key == QStringLiteral("name"))
        return meta.name;
    if (key == QStringLiteral("timeFormat"))
        return meta.timeFormat;
    if (key == QStringLiteral("createdTime"))
        return meta.createdTime.isValid() ? meta.createdTime.toString(kDateTimeFormat) : QString();
    if (key == QStringLiteral("updatedTime"))
        return meta.updatedTime.isValid() ? meta.updatedTime.toString(kDateTimeFormat) : QString();
    if (key == QStringLiteral("showStartTime"))
        return meta.showStartMs < 0 ? QString() : showTimeText(meta.showStartMs);
    if (key == QStringLiteral("showEndTime"))
        return meta.showEndMs < 0 ? QString() : showTimeText(meta.showEndMs);
    if (key == QStringLiteral("constrainEventsToShowWindow"))
        return meta.constrainEventsToShowWindow ? QStringLiteral("true") : QStringLiteral("false");
    // schema 里新增的普通属性：按文本存起来，无需再改核心代码。
    return meta.extraProperties.value(key);
}

void Project::setPropertyValue(const QString &key, const QString &value)
{
    // 创建时间/更新时间由系统维护：属性页与新建窗口都改不了。
    if (isReadonlyProperty(key))
        return;
    if (key == QStringLiteral("name")) {
        meta.name = value.trimmed();
        return;
    }
    if (key == QStringLiteral("timeFormat")) {
        const QString format = value.trimmed().toLower();
        if (format == QStringLiteral("24h") || format == QStringLiteral("12h"))
            meta.timeFormat = format;
        return;
    }
    if (key == QStringLiteral("showStartTime")) {
        meta.showStartMs = showTimeFromText(value);
        return;
    }
    if (key == QStringLiteral("showEndTime")) {
        meta.showEndMs = showTimeFromText(value);
        return;
    }
    if (key == QStringLiteral("constrainEventsToShowWindow")) {
        const QString flag = value.trimmed().toLower();
        meta.constrainEventsToShowWindow = (flag == QStringLiteral("true") || flag == QStringLiteral("1"));
        return;
    }
    meta.extraProperties.insert(key, value);
}

bool Project::isReadonlyProperty(const QString &key)
{
    return key == QStringLiteral("createdTime") || key == QStringLiteral("updatedTime");
}

void Project::applyPropertyDefaults()
{
    const QJsonObject schema = propertySchema();
    const QJsonArray fields = schema.value(QStringLiteral("fields")).toArray();
    for (const QJsonValue &value : fields) {
        const QJsonObject field = value.toObject();
        const QString key = field.value(QStringLiteral("key")).toString();
        if (key.isEmpty())
            continue;
        if (isReadonlyProperty(key))
            continue; // 只读字段由系统维护，不填默认值
        if (!propertyValue(key).isEmpty())
            continue; // 已经有值：不覆盖
        QString defaultValue = field.value(QStringLiteral("default")).toString();
        if (defaultValue == QStringLiteral("@now"))
            defaultValue = QDateTime::currentDateTime().toString(kDateTimeFormat);
        setPropertyValue(key, defaultValue);
    }
}

bool ProjectSerializer::save(const QString &path, const Project &project, QString *error)
{
    // 项目文件是加密格式：JSON 明文加密后落盘，别的工具打不开。
    const QByteArray plain = QJsonDocument(project.toJson()).toJson(QJsonDocument::Indented);
    const QByteArray encrypted = encryptProjectData(plain);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(encrypted);
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

std::unique_ptr<Project> ProjectSerializer::load(const QString &path, QString *error,
                                                 QStringList *skipped)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return nullptr;
    }
    QByteArray content = file.readAll();
    if (isEncryptedProjectFile(content)) {
        bool ok = false;
        content = decryptProjectData(content, &ok);
        if (!ok) {
            if (error) *error = QStringLiteral("项目文件解密失败：文件已损坏或不是本程序保存的");
            return nullptr;
        }
    }
    // 兼容旧版明文项目文件：不是加密格式就按 JSON 读。
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(content, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = parseError.errorString();
        return nullptr;
    }
    auto project = Project::fromJson(doc.object(), error, skipped);
    if (!project)
        return nullptr;
    // 老版本的项目文件没有创建/更新时间：用文件系统的创建/修改时间兜底，
    // 这样卡片上的「创建时间 / 更新时间」不会是空的。
    const QFileInfo info(path);
    if (!project->meta.createdTime.isValid()) {
        project->meta.createdTime = info.birthTime();
        if (!project->meta.createdTime.isValid())
            project->meta.createdTime = info.lastModified();
    }
    if (!project->meta.updatedTime.isValid())
        project->meta.updatedTime = info.lastModified();
    return project;
}

bool ProjectSerializer::loadPluginConfig(const QString &path, PluginConfigData *config,
                                         QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    QByteArray content = file.readAll();
    if (isEncryptedProjectFile(content)) {
        bool ok = false;
        content = decryptProjectData(content, &ok);
        if (!ok) {
            if (error) *error = QStringLiteral("项目文件解密失败：文件已损坏或不是本程序保存的");
            return false;
        }
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(content, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = parseError.errorString();
        return false;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("schema")).toString() != QStringLiteral("lightshow-project")
        || obj.value(QStringLiteral("version")).toInt(0) != 1) {
        if (error) *error = QStringLiteral("项目 schema 或版本不支持");
        return false;
    }
    readPluginConfig(obj, config);
    return true;
}

} // namespace ls
