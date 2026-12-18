#include "UiViewModel.h"

#include "lightshow/ComponentPlugin.h"
#include "lightshow/ProjectCrypto.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTime>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QtTest>

class TestViewModel : public QObject
{
    Q_OBJECT

private slots:
    void projectWorkflow();
    void paletteCategories();
    void queueNaming();
    void queueCopy();
    void eventEnabled();
    void addQueueWithoutGateway();
    void startupLogFormat();
    void eventDefaultValues();
    void unifiedEventProtocol();
    void logFileWritten();
    void autoSaveProject();
    void queueGatewayAssociation();
    void gatewayConfigRoundTrip();
    void timelineTickRebuild();
    void wallClock();
    void directoryListing();
    void drivesAndDefaultDirectory();
    void closeProject();
    void avPlaybackCardsInPalette();
};

void TestViewModel::projectWorkflow()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("P5 测试项目")));
    QCOMPARE(vm.projectName(), QStringLiteral("P5 测试项目"));
    QVERIFY(vm.queues().isEmpty());

    QVERIFY(vm.addQueue(QStringLiteral("light")));
    QCOMPARE(vm.queues().size(), 1);
    const QVariantMap queue = vm.queues().first().toMap();
    const QString queueId = queue.value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());

    // 新建队列的轨道宽度默认取时间轴可视宽度（与刻度同一像素比例）。
    const double timelineWidth = vm.timeline().value(QStringLiteral("contentWidthPx")).toDouble();
    QVERIFY(timelineWidth > 0.0);
    QCOMPARE(queue.value(QStringLiteral("widthPx")).toDouble(), timelineWidth);

    // 轨道宽度可修改，且会被限制在 240~20000 像素之间。
    QVERIFY(vm.setQueueWidth(queueId, 900.0));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("widthPx")).toDouble(), 900.0);
    QVERIFY(vm.setQueueWidth(queueId, 10.0));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("widthPx")).toDouble(), 240.0);
    QVERIFY(vm.setQueueWidth(queueId, 50000.0));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("widthPx")).toDouble(), 20000.0);
    QVERIFY(vm.setQueueWidth(queueId, timelineWidth));

    QVERIFY(vm.canAddEvent(queueId, QStringLiteral("light")));
    QVERIFY(!vm.canAddEvent(queueId, QStringLiteral("sound")));
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 5000));

    const QVariantList events = vm.queues().first().toMap().value(QStringLiteral("events")).toList();
    QCOMPARE(events.size(), 1);
    const QString eventId = events.first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!eventId.isEmpty());

    QVariantMap changes;
    changes.insert(QStringLiteral("name"), QStringLiteral("开场亮灯"));
    changes.insert(QStringLiteral("color"), QStringLiteral("#FF0000"));
    changes.insert(QStringLiteral("timeMs"), 8000.0);
    changes.insert(QStringLiteral("widthPx"), 200.0);
    QVERIFY(vm.setEventProperties(queueId, eventId, changes));

    // 项目属性：按当前项目的属性 schema 读写，不使用逐字段的 UI 接口属性。
    QCOMPARE(vm.projectInfo().value(QStringLiteral("name")).toString(),
             QStringLiteral("P5 测试项目"));
    const QVariantList fields = vm.projectFields();
    QStringList fieldKeys;
    for (const QVariant &entry : fields)
        fieldKeys.append(entry.toMap().value(QStringLiteral("key")).toString());
    QVERIFY(fieldKeys.contains(QStringLiteral("name")));
    QVERIFY(fieldKeys.contains(QStringLiteral("timeFormat")));
    // 创建时间与更新时间：系统维护的只读属性。
    QVERIFY(fieldKeys.contains(QStringLiteral("createdTime")));
    QVERIFY(fieldKeys.contains(QStringLiteral("updatedTime")));
    QVERIFY(fieldKeys.contains(QStringLiteral("showStartTime")));
    QVERIFY(fieldKeys.contains(QStringLiteral("showEndTime")));
    // 属性页不含 UI 接口属性（颜色、边框等）。
    QVERIFY(!fieldKeys.contains(QStringLiteral("color")));
    QVERIFY(!fieldKeys.contains(QStringLiteral("background")));

    // 新建项目时所有属性都有默认值：属性页一打开就能改，不会是空值。
    for (const QVariant &entry : fields) {
        const QString key = entry.toMap().value(QStringLiteral("key")).toString();
        QVERIFY2(!vm.projectProperty(key).toString().isEmpty(), qPrintable(key));
    }
    QCOMPARE(vm.projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(vm.projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));

    // 时间轴是整天 24 小时制：表演开始/结束时间是绝对时刻。
    // 事件时间是相对表演起点的码（8 秒），绝对时刻对应 19:30:08。
    QCOMPARE(vm.showStartMs(), 19 * 3600000LL + 30 * 60000LL);
    QCOMPARE(vm.showEndMs(), 22 * 3600000LL + 15 * 60000LL);
    const QVariantMap eventAfterChange =
        vm.queues().first().toMap().value(QStringLiteral("events")).toList().first().toMap();
    QCOMPARE(eventAfterChange.value(QStringLiteral("timeMs")).toDouble(), 8000.0);
    QCOMPARE(eventAfterChange.value(QStringLiteral("absoluteTimeMs")).toDouble(),
             19 * 3600000LL + 30 * 60000LL + 8000.0);
    // 队列轨道与时间轴同一套绝对坐标：事件位置按绝对时刻计算，
    // 这样事件在轨道上的位置与时间轴刻度一一对应。
    const double expectedEventX =
        (19 * 3600000LL + 30 * 60000LL + 8000.0) / 60000.0
        * vm.timeline().value(QStringLiteral("pixelsPerMinute")).toDouble();
    QVERIFY2(qAbs(eventAfterChange.value(QStringLiteral("xPx")).toDouble() - expectedEventX) < 1.0,
             "事件在队列轨道上的位置应按绝对时刻计算");

    QVariantMap projectChanges;
    projectChanges.insert(QStringLiteral("timeFormat"), QStringLiteral("12h"));
    projectChanges.insert(QStringLiteral("showStartTime"), QStringLiteral("19:30:00"));
    projectChanges.insert(QStringLiteral("showEndTime"), QStringLiteral("22:15:00"));
    // 创建时间与更新时间由系统维护，改了也不生效。
    projectChanges.insert(QStringLiteral("createdTime"), QStringLiteral("2000-01-01 00:00:00"));
    QVERIFY(vm.setProjectProperties(projectChanges));
    QCOMPARE(vm.projectInfo().value(QStringLiteral("timeFormat")).toString(),
             QStringLiteral("12h"));
    QVERIFY(!vm.projectInfo().value(QStringLiteral("createdTimeText")).toString().isEmpty());
    QVERIFY(vm.projectProperty(QStringLiteral("createdTime")).toString()
            != QStringLiteral("2000-01-01 00:00:00"));
    QCOMPARE(vm.projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(vm.projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("enabled")).toBool(), true);
    QVERIFY(vm.setQueueEnabled(queueId, false));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("enabled")).toBool(), false);

    // 加载项目配置文件后复原队列使能状态与时间属性。
    QTemporaryDir activeDir;
    QVERIFY(activeDir.isValid());
    const QString activePath = activeDir.path() + QStringLiteral("/active.lsproj");
    QVERIFY(vm.saveProject(activePath));
    UiViewModel activeVm;
    QVERIFY(activeVm.openProject(activePath));
    QCOMPARE(activeVm.queues().first().toMap().value(QStringLiteral("enabled")).toBool(), false);
    QCOMPARE(activeVm.projectInfo().value(QStringLiteral("timeFormat")).toString(),
             QStringLiteral("12h"));
    // 创建时间与更新时间随项目文件一起保存与恢复。
    QCOMPARE(activeVm.projectInfo().value(QStringLiteral("createdTimeText")).toString(),
             vm.projectInfo().value(QStringLiteral("createdTimeText")).toString());
    QCOMPARE(activeVm.projectProperty(QStringLiteral("createdTime")).toString(),
             vm.projectProperty(QStringLiteral("createdTime")).toString());
    // 开始/结束表演时间随项目文件一起保存与恢复。
    QCOMPARE(activeVm.projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(activeVm.projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));
    QVERIFY(!activeVm.projectInfo().value(QStringLiteral("configFile")).toString().isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/p5.lsproj");
    QVERIFY(vm.saveProject(path));

    UiViewModel reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.queues().size(), 1);
    const QVariantList restored =
        reopened.queues().first().toMap().value(QStringLiteral("events")).toList();
    QCOMPARE(restored.size(), 1);
    const QVariantMap event = restored.first().toMap();
    QCOMPARE(event.value(QStringLiteral("name")).toString(), QStringLiteral("开场亮灯"));
    QCOMPARE(event.value(QStringLiteral("color")).toString(), QStringLiteral("#ff0000"));
    QCOMPARE(event.value(QStringLiteral("timeMs")).toLongLong(), qint64(8000));
    QCOMPARE(event.value(QStringLiteral("widthPx")).toDouble(), 200.0);

    QVERIFY(reopened.removeEvent(
        reopened.queues().first().toMap().value(QStringLiteral("id")).toString(),
        event.value(QStringLiteral("id")).toString()));
    QVERIFY(reopened.queues().first().toMap().value(QStringLiteral("events")).toList().isEmpty());
}

void TestViewModel::paletteCategories()
{
    UiViewModel vm;
    const QVariantList palette = vm.palette();
    QVERIFY(palette.size() >= 9);

    QHash<QString, QString> categoryOfType;
    for (const QVariant &entry : palette) {
        const QVariantMap item = entry.toMap();
        const QString typeId = item.value(QStringLiteral("typeId")).toString();
        const QString category = item.value(QStringLiteral("category")).toString();
        QVERIFY2(!category.isEmpty(), qPrintable(typeId));
        categoryOfType.insert(typeId, category);
    }

    // 同属一个分类的类型归为一组（灯光类：light 与 led）。
    QVERIFY(categoryOfType.contains(QStringLiteral("light")));
    QVERIFY(categoryOfType.contains(QStringLiteral("led")));
    QCOMPARE(categoryOfType.value(QStringLiteral("light")),
             categoryOfType.value(QStringLiteral("led")));
    // 不同分类分开（灯光类与音视频类）。
    QVERIFY(categoryOfType.value(QStringLiteral("light"))
            != categoryOfType.value(QStringLiteral("av")));
}

void TestViewModel::queueNaming()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("队列改名测试")));
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());

    // 类型显示名（队列卡片左侧的类型标签）。
    QCOMPARE(vm.typeDisplayName(QStringLiteral("light")), QStringLiteral("灯光控制"));
    QCOMPARE(vm.typeDisplayName(QStringLiteral("mechanical")), QStringLiteral("机械控制"));
    QCOMPARE(vm.typeDisplayName(QStringLiteral("不存在的类型")), QStringLiteral("不存在的类型"));

    // 队列改名并持久化。
    QVERIFY(vm.setQueueName(queueId, QStringLiteral("主灯光")));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("主灯光"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/rename.lsproj");
    QVERIFY(vm.saveProject(path));
    UiViewModel reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.queues().first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("主灯光"));
}

void TestViewModel::queueCopy()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("队列复制测试")));
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.setQueueName(queueId, QStringLiteral("主灯光")));
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 5000));
    const QString eventId = vm.queues().first().toMap().value(QStringLiteral("events")).toList()
                                 .first().toMap().value(QStringLiteral("id")).toString();

    QVERIFY(vm.copyQueue(queueId));
    QCOMPARE(vm.queues().size(), 2);

    // 副本追加到末尾，名称加“副本”，id 与原队列不同。
    const QVariantMap copy = vm.queues().at(1).toMap();
    const QString copyId = copy.value(QStringLiteral("id")).toString();
    QVERIFY(!copyId.isEmpty());
    QVERIFY(copyId != queueId);
    QCOMPARE(copy.value(QStringLiteral("name")).toString(), QStringLiteral("主灯光副本"));
    QCOMPARE(copy.value(QStringLiteral("typeId")).toString(), QStringLiteral("light"));
    QCOMPARE(copy.value(QStringLiteral("enabled")).toBool(), true);

    // 事件一并复制：时间保留、id 重新分配。
    const QVariantList copyEvents = copy.value(QStringLiteral("events")).toList();
    QCOMPARE(copyEvents.size(), 1);
    const QVariantMap copyEvent = copyEvents.first().toMap();
    QVERIFY(copyEvent.value(QStringLiteral("id")).toString() != eventId);
    QCOMPARE(copyEvent.value(QStringLiteral("timeMs")).toLongLong(), qint64(5000));
    QCOMPARE(copyEvent.value(QStringLiteral("enabled")).toBool(), true);

    // 单个事件复制：同队列追加副本，名称后缀、id 与时间均正确处理。
    QVERIFY(vm.copyEvent(queueId, eventId));
    const QVariantList copied = vm.queues().first().toMap()
                                    .value(QStringLiteral("events")).toList();
    QCOMPARE(copied.size(), 2);
    const QVariantMap eventCopy = copied.last().toMap();
    QVERIFY(eventCopy.value(QStringLiteral("id")).toString() != eventId);
    QVERIFY(eventCopy.value(QStringLiteral("name")).toString()
                .endsWith(QStringLiteral(" 副本")));
    QCOMPARE(eventCopy.value(QStringLiteral("timeMs")).toLongLong(), qint64(5000));
}

void TestViewModel::eventEnabled()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("事件使能测试")));
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 5000));
    const QString eventId = vm.queues().first().toMap().value(QStringLiteral("events")).toList()
                                 .first().toMap().value(QStringLiteral("id")).toString();

    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("events")).toList().first().toMap()
                 .value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("events")).toList().first().toMap()
                 .value(QStringLiteral("triggerable")).toBool(), true);

    QVariantMap changes;
    changes.insert(QStringLiteral("enabled"), false);
    QVERIFY(vm.setEventProperties(queueId, eventId, changes));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("events")).toList().first().toMap()
                 .value(QStringLiteral("enabled")).toBool(), false);
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("enabled")).toBool(), false);

    // 可触发与使能独立：使能仍为 false，关闭可触发后两个状态分别保留。
    QVariantMap triggerableChange;
    triggerableChange.insert(QStringLiteral("triggerable"), false);
    QVERIFY(vm.setEventProperties(queueId, eventId, triggerableChange));
    const QVariantMap eventMap = vm.queues().first().toMap()
                                    .value(QStringLiteral("events")).toList().first().toMap();
    QCOMPARE(eventMap.value(QStringLiteral("enabled")).toBool(), false);
    QCOMPARE(eventMap.value(QStringLiteral("triggerable")).toBool(), false);
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("triggerable")).toBool(), false);

    QVariantMap enableAgain;
    enableAgain.insert(QStringLiteral("enabled"), true);
    QVERIFY(vm.setEventProperties(queueId, eventId, enableAgain));
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("triggerable")).toBool(), false);
}

void TestViewModel::addQueueWithoutGateway()
{
    // 构造一个没有任何网关的项目配置。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/no-gateway.lsproj");

    QJsonObject project;
    project.insert(QStringLiteral("id"), QStringLiteral("no-gw"));
    project.insert(QStringLiteral("name"), QStringLiteral("无网关项目"));
    project.insert(QStringLiteral("durationMs"), 86400000);

    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("lightshow-project"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("project"), project);
    root.insert(QStringLiteral("gateways"), QJsonArray());
    root.insert(QStringLiteral("queues"), QJsonArray());

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();

    UiViewModel vm;
    QVERIFY(vm.openProject(path));
    QCOMPARE(vm.projectInfo().value(QStringLiteral("gateways")).toList().size(), 0);
    QCOMPARE(vm.queues().size(), 0);

    // 队列可任意添加：没有网关也不影响新增队列与事件。
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    QCOMPARE(vm.queues().size(), 1);
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 3000));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("events")).toList().size(), 1);
    QVERIFY(vm.addQueue(QStringLiteral("power")));
    QCOMPARE(vm.queues().size(), 2);

    // 运行期才检查条件：演出运行中不能再新增队列。
    QVERIFY(vm.start());
    QVERIFY(vm.running());
    QVERIFY(!vm.addQueue(QStringLiteral("sound")));
    QCOMPARE(vm.queues().size(), 2);
    QVERIFY2(vm.lastError().contains(QStringLiteral("运行中")),
             qPrintable(vm.lastError()));
    vm.stop();

    // 网关全部禁用同样不影响新增队列。
    QJsonObject disabledGateway;
    disabledGateway.insert(QStringLiteral("id"), QStringLiteral("gw-off"));
    disabledGateway.insert(QStringLiteral("name"), QStringLiteral("停用网关"));
    disabledGateway.insert(QStringLiteral("enabled"), false);
    QJsonArray gatewayArray;
    gatewayArray.append(disabledGateway);
    root.insert(QStringLiteral("gateways"), gatewayArray);
    const QString disabledPath = dir.path() + QStringLiteral("/disabled-gateway.lsproj");
    QFile disabledFile(disabledPath);
    QVERIFY(disabledFile.open(QIODevice::WriteOnly | QIODevice::Text));
    disabledFile.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    disabledFile.close();

    UiViewModel disabledVm;
    QVERIFY(disabledVm.openProject(disabledPath));
    QVERIFY(disabledVm.addQueue(QStringLiteral("light")));
    QCOMPARE(disabledVm.queues().size(), 1);

    // 保存的配置不再带网关引用。
    UiViewModel okVm;
    QVERIFY(okVm.newProject(QStringLiteral("有网关项目")));
    QVERIFY(okVm.addQueue(QStringLiteral("light")));
    QCOMPARE(okVm.queues().size(), 1);
    const QString okQueueId = okVm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!okQueueId.isEmpty());
    QVERIFY(okVm.addEvent(okQueueId, QStringLiteral("light"), 3000));
    QCOMPARE(okVm.queues().first().toMap().value(QStringLiteral("events")).toList().size(), 1);

    const QString savedPath = dir.path() + QStringLiteral("/saved.lsproj");
    QVERIFY(okVm.saveProject(savedPath));
    QFile saved(savedPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    // 项目文件是加密格式：读出来先解密。
    bool decrypted = false;
    const QByteArray plain = ls::decryptProjectData(saved.readAll(), &decrypted);
    QVERIFY(decrypted);
    const QJsonObject savedRoot = QJsonDocument::fromJson(plain).object();
    const QJsonArray savedQueues = savedRoot.value(QStringLiteral("queues")).toArray();
    QCOMPARE(savedQueues.size(), 1);
    const QJsonObject savedQueue = savedQueues.first().toObject();
    // 关联网关：未关联时为空（用项目默认网关）。
    QCOMPARE(savedQueue.value(QStringLiteral("gateway")).toString(), QString());
    QCOMPARE(savedQueue.value(QStringLiteral("enabled")).toBool(), true);
}

void TestViewModel::startupLogFormat()
{
    UiViewModel vm;
    // 程序启动后就要有日志：时间 + 类型 + 内容。
    QVERIFY2(!vm.logLines().isEmpty(), "程序启动后没有日志");
    const QString first = vm.logLines().first();
    QVERIFY2(first.contains(QStringLiteral("信息")), qPrintable(first));
    QVERIFY2(first.contains(QStringLiteral("程序已启动")), qPrintable(first));
    // 时间戳：yyyy-MM-dd HH:mm:ss.zzz
    QRegularExpression stamp(QStringLiteral("^\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}\\.\\d{3}"));
    QVERIFY2(stamp.match(first).hasMatch(), qPrintable(first));

    // 结构化条目：时间 / 类型 / 内容。
    const QVariantList entries = vm.logEntries();
    QVERIFY(!entries.isEmpty());
    const QVariantMap entry = entries.first().toMap();
    QVERIFY(entry.contains(QStringLiteral("time")));
    QVERIFY(entry.contains(QStringLiteral("level")));
    QVERIFY(entry.contains(QStringLiteral("text")));
    QCOMPARE(entry.value(QStringLiteral("level")).toString(), QStringLiteral("信息"));
    QCOMPARE(entry.value(QStringLiteral("text")).toString(), QStringLiteral("程序已启动"));
}

void TestViewModel::eventDefaultValues()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("事件默认值")));
    // 内置类型（light）：方法、参数与目标点位都该有默认值。
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 0));
    const QString eventId = vm.queues().first().toMap()
                                .value(QStringLiteral("events")).toList().first().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!eventId.isEmpty());

    const QVariantList fields = vm.eventFields(queueId, eventId);
    QVERIFY(!fields.isEmpty());
    for (const QVariant &entry : fields) {
        const QVariantMap item = entry.toMap();
        const QString key = item.value(QStringLiteral("key")).toString();
        // 从机地址按约定留空（按设备填写），其余字段都要有默认值。
        if (key == QStringLiteral("params.slave"))
            continue;
        const QVariant value = vm.eventProperty(queueId, eventId, key);
        QVERIFY2(!value.toString().isEmpty(),
                 qPrintable(QStringLiteral("事件字段没有默认值: %1").arg(key)));
    }
    // 方法名与槽位也落在事件对象里。
    QVERIFY(!vm.eventProperty(queueId, eventId, QStringLiteral("protocol")).toString().isEmpty());
}

void TestViewModel::autoSaveProject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    UiViewModel vm;
    QVERIFY(vm.setDefaultProjectDirectory(dir.path()));

    // 新建项目：立即保存到默认目录，文件随之生成。
    QVERIFY(vm.newProject(QStringLiteral("自动保存")));
    const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("自动保存.lsproj"));
    QVERIFY2(QFile::exists(path), qPrintable(path));

    // 改动后自动保存：加了事件，等延时合并写盘后文件里应能看到事件。
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 0));
    QTest::qWait(2600);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    bool decrypted = false;
    const QByteArray plain = ls::decryptProjectData(file.readAll(), &decrypted);
    QVERIFY(decrypted);
    const QJsonObject root = QJsonDocument::fromJson(plain).object();
    const QJsonArray queues = root.value(QStringLiteral("queues")).toArray();
    QVERIFY(!queues.isEmpty());
    QVERIFY2(!queues.first().toObject().value(QStringLiteral("events")).toArray().isEmpty(),
             "自动保存后文件里没有事件");
    file.close();

    // 项目文件是加密格式：直接打开看不到 JSON 内容，别的工具打不开。
    {
        QFile raw(path);
        QVERIFY(raw.open(QIODevice::ReadOnly));
        const QByteArray bytes = raw.readAll();
        QVERIFY2(!bytes.contains("lightshow-project"), "项目文件里能读到明文 JSON");
        QVERIFY2(!bytes.contains("\"queues\""), "项目文件里能读到明文 JSON");
        QVERIFY(ls::isEncryptedProjectFile(bytes));
    }

    // 关闭程序前再存一次（自动保存接口本身可用）。
    QVERIFY(vm.autoSaveProject());
    // 备份文件：自动保存会覆盖原文件，留一份 .bak 便于回退。
    QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
}

void TestViewModel::logFileWritten()
{
    UiViewModel vm;
    // 日志必须落盘：启动后日志文件就已生成，并写入了启动记录。
    const QString path = vm.logFilePath();
    QVERIFY2(QFile::exists(path), qPrintable(path));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(file.readAll());
    QVERIFY2(content.contains(QStringLiteral("程序已启动")), "日志文件里没有启动记录");
    // 格式：时间 + 类型 + 内容。
    QVERIFY(content.contains(QStringLiteral("信息")));
    file.close();

    // 再追加一条日志后，文件内容随之增长。
    const qint64 before = QFileInfo(path).size();
    vm.setEventProtocol(QStringLiteral("Modbus TCP"));
    QVERIFY(QFileInfo(path).size() > before);
}

void TestViewModel::unifiedEventProtocol()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("统一协议")));
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();

    // 默认是 Modbus（写多个寄存器）。
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 0));
    const QString eventId = vm.queues().first().toMap().value(QStringLiteral("events")).toList().first()
                                .toMap().value(QStringLiteral("id")).toString();
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("protocol")).toString(),
             QStringLiteral("Modbus TCP"));

    // 改成 ArtNet 后，所有事件统一用 ArtNet：一个事件也不能各用各的。
    // 走视图模型入口（与程序配置一致），测试结束恢复默认。
    QVERIFY(vm.setEventProtocol(QStringLiteral("ArtNet")));
    QVERIFY(vm.addEvent(queueId, QStringLiteral("light"), 0));
    const QVariantList events = vm.queues().first().toMap().value(QStringLiteral("events")).toList();
    QCOMPARE(events.size(), 2);
    for (const QVariant &entry : events) {
        const QString id = entry.toMap().value(QStringLiteral("id")).toString();
        QCOMPARE(vm.eventProperty(queueId, id, QStringLiteral("protocol")).toString(),
                 QStringLiteral("ArtNet"));
    }
    // 逐事件改协议无效：协议由程序配置统一决定。
    QVariantMap change;
    change.insert(QStringLiteral("protocol"), QStringLiteral("rawHex"));
    vm.setEventProperties(queueId, eventId, change);
    QCOMPARE(vm.eventProperty(queueId, eventId, QStringLiteral("protocol")).toString(),
             QStringLiteral("ArtNet"));

    // 恢复默认协议，免得影响后续用例与本机配置。
    vm.setEventProtocol(QStringLiteral("Modbus TCP"));
}

void TestViewModel::queueGatewayAssociation()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("队列关联网关")));
    QVariantMap gateway;
    gateway.insert(QStringLiteral("id"), QStringLiteral("gw-1"));
    gateway.insert(QStringLiteral("name"), QStringLiteral("网关一"));
    gateway.insert(QStringLiteral("enabled"), true);
    gateway.insert(QStringLiteral("protocol"), QStringLiteral("Modbus TCP"));
    gateway.insert(QStringLiteral("uplinkType"), QStringLiteral("Modbus TCP"));
    gateway.insert(QStringLiteral("host"), QStringLiteral("192.168.1.10"));
    gateway.insert(QStringLiteral("port"), 502);
    QVERIFY(vm.applyGatewayConfigs(QVariantList{gateway}));

    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    // 初始未关联：用项目默认网关。
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("gatewayId")).toString(), QString());

    // 关联网关：队列的事件触发内容发给这个网关。
    QVERIFY(vm.setQueueGateway(queueId, QStringLiteral("gw-1")));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("gatewayId")).toString(),
             QStringLiteral("gw-1"));

    // 不存在的网关不接受。
    QVERIFY(!vm.setQueueGateway(queueId, QStringLiteral("gw-none")));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("gatewayId")).toString(),
             QStringLiteral("gw-1"));

    // 取消关联：回到项目默认网关。
    QVERIFY(vm.setQueueGateway(queueId, QString()));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("gatewayId")).toString(), QString());
}

void TestViewModel::gatewayConfigRoundTrip()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("网关配置测试")));

    // 新建项目自带一个本地网关。
    QVariantList configs = vm.gatewayConfigs();
    QCOMPARE(configs.size(), 1);
    QVariantMap local = configs.first().toMap();
    QCOMPARE(local.value(QStringLiteral("id")).toString(), QStringLiteral("gw-local"));
    QCOMPARE(local.value(QStringLiteral("protocol")).toString(), QStringLiteral("Modbus TCP"));

    // 读取项目卡片上的网关摘要（含连接参数）。
    const QVariantList summary = vm.projectInfo().value(QStringLiteral("gateways")).toList();
    QCOMPARE(summary.size(), 1);

    // 改为 MQTT 网关：服务器 IP、端口、账号、密码与主题。
    QVariantMap mqtt;
    mqtt.insert(QStringLiteral("id"), QStringLiteral("gw-local"));
    mqtt.insert(QStringLiteral("name"), QStringLiteral("MQTT 网关"));
    mqtt.insert(QStringLiteral("enabled"), true);
    mqtt.insert(QStringLiteral("protocol"), QStringLiteral("MQTT"));
    mqtt.insert(QStringLiteral("uplinkType"), QStringLiteral("MQTT"));
    mqtt.insert(QStringLiteral("host"), QStringLiteral("192.168.1.12"));
    mqtt.insert(QStringLiteral("port"), 1883);
    mqtt.insert(QStringLiteral("username"), QStringLiteral("lightshow"));
    mqtt.insert(QStringLiteral("password"), QStringLiteral("secret"));
    mqtt.insert(QStringLiteral("topic"), QStringLiteral("lightshow/venue1"));
    QVERIFY(vm.applyGatewayConfigs(QVariantList{mqtt}));

    configs = vm.gatewayConfigs();
    QCOMPARE(configs.size(), 1);
    const QVariantMap saved = configs.first().toMap();
    QCOMPARE(saved.value(QStringLiteral("name")).toString(), QStringLiteral("MQTT 网关"));
    QCOMPARE(saved.value(QStringLiteral("protocol")).toString(), QStringLiteral("MQTT"));
    QCOMPARE(saved.value(QStringLiteral("host")).toString(), QStringLiteral("192.168.1.12"));
    QCOMPARE(saved.value(QStringLiteral("port")).toInt(), 1883);
    QCOMPARE(saved.value(QStringLiteral("username")).toString(), QStringLiteral("lightshow"));
    QCOMPARE(saved.value(QStringLiteral("password")).toString(), QStringLiteral("secret"));
    QCOMPARE(saved.value(QStringLiteral("topic")).toString(), QStringLiteral("lightshow/venue1"));

    // 项目卡片摘要同步更新。
    const QVariantMap summaryItem = vm.projectInfo().value(QStringLiteral("gateways")).toList()
                                        .first().toMap();
    QCOMPARE(summaryItem.value(QStringLiteral("host")).toString(), QStringLiteral("192.168.1.12"));
    QCOMPARE(summaryItem.value(QStringLiteral("port")).toInt(), 1883);

    // 保存与重新加载后配置保持一致。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/gateway.lsproj");
    QVERIFY(vm.saveProject(path));
    UiViewModel reopened;
    QVERIFY(reopened.openProject(path));
    const QVariantList restored = reopened.gatewayConfigs();
    QCOMPARE(restored.size(), 1);
    QCOMPARE(restored.first().toMap().value(QStringLiteral("protocol")).toString(),
             QStringLiteral("MQTT"));
    QCOMPARE(restored.first().toMap().value(QStringLiteral("topic")).toString(),
             QStringLiteral("lightshow/venue1"));

    // 新增与删除网关。
    QVariantMap udp;
    udp.insert(QStringLiteral("id"), QString());
    udp.insert(QStringLiteral("name"), QStringLiteral("UDP 网关"));
    udp.insert(QStringLiteral("protocol"), QStringLiteral("Modbus UDP"));
    udp.insert(QStringLiteral("uplinkType"), QStringLiteral("Modbus UDP"));
    udp.insert(QStringLiteral("host"), QStringLiteral("192.168.1.11"));
    udp.insert(QStringLiteral("port"), 5020);
    QVariantList both;
    both.append(saved);
    both.append(udp);
    QVERIFY(vm.applyGatewayConfigs(both));
    QCOMPARE(vm.gatewayConfigs().size(), 2);
    QVERIFY(!vm.gatewayConfigs().at(1).toMap().value(QStringLiteral("id")).toString().isEmpty());

    QVERIFY(vm.applyGatewayConfigs(QVariantList{saved}));
    QCOMPARE(vm.gatewayConfigs().size(), 1);
}

void TestViewModel::timelineTickRebuild()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("刻度测试项目")));

    QSignalSpy tickSpy(&vm, &UiViewModel::ticksChanged);
    QSignalSpy timelineSpy(&vm, &UiViewModel::timelineChanged);

    // 刻度属性只在真正变化时重建，避免播放头刷新时反复销毁重建界面元素。
    QVERIFY(vm.setZoom(1.0));
    tickSpy.clear();
    timelineSpy.clear();
    // 同样的缩放值不应触发刻度重建（窗口跟随期间刻度本身没变）。
    QVERIFY(vm.setZoom(1.0));
    vm.seek(1000.0);
    QCOMPARE(tickSpy.count(), 0);
    QVERIFY(timelineSpy.count() > 0);

    // 缩放倍率最小为 1 倍，界面与核心层口径一致。
    QCOMPARE(vm.zoomRange().value(QStringLiteral("min")).toDouble(), 1.0);
    QCOMPARE(vm.zoomRange().value(QStringLiteral("max")).toDouble(), 20.0);
    QVERIFY(vm.setZoom(0.2));
    QCOMPARE(vm.timeline().value(QStringLiteral("zoom")).toDouble(), 1.0);

    // 缩放值改变后刻度必须重建。
    QVERIFY(vm.setZoom(4.0));
    QVERIFY(tickSpy.count() > 0);

    // 刻度数量受上限约束，界面元素数量才不会失控。
    const QVariantList ticks = vm.ticks();
    QVERIFY(!ticks.isEmpty());
    QVERIFY2(ticks.size() <= 3000,
             qPrintable(QStringLiteral("刻度数量超出上限: %1").arg(ticks.size())));

    // 带标签的刻度单独成表，且数量不超过刻度总数。
    const QVariantList labels = vm.tickLabels();
    QVERIFY(!labels.isEmpty());
    QVERIFY(labels.size() <= ticks.size());
    for (const QVariant &entry : labels) {
        QVERIFY(!entry.toMap().value(QStringLiteral("label")).toString().isEmpty());
    }

    // 放大到 5/10/15/20 倍时必须补充标签，否则界面无法定位时间。
    QVERIFY(vm.setZoom(1.0));
    const int overviewLabelCount = vm.tickLabels().size();
    QVERIFY(overviewLabelCount > 0);
    for (double zoom : {5.0, 10.0, 15.0, 20.0}) {
        QVERIFY(vm.setZoom(zoom));
        const int zoomLabelCount = vm.tickLabels().size();
        QVERIFY2(zoomLabelCount > overviewLabelCount,
                 qPrintable(QStringLiteral("缩放 %1 倍标签没有增加: %2")
                                .arg(zoom).arg(zoomLabelCount)));
        // 标签是界面元素，数量必须受预算约束。
        QVERIFY2(zoomLabelCount <= 800,
                 qPrintable(QStringLiteral("缩放 %1 倍标签数量失控: %2")
                                .arg(zoom).arg(zoomLabelCount)));
    }
}

void TestViewModel::wallClock()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("时钟测试项目")));

    // 系统当前时刻：当日 0 点起的毫秒数，与演出时钟无关。
    const qint64 expected = QTime::currentTime().msecsSinceStartOfDay();
    const qint64 actual = static_cast<qint64>(vm.wallClockMs());
    QVERIFY2(qAbs(actual - expected) < 1000,
             qPrintable(QStringLiteral("系统当前时刻异常: %1 / %2").arg(actual).arg(expected)));
    QVERIFY(actual >= 0 && actual < 86400000);

    // 文本格式跟随项目时间制。
    const QString text = vm.formatWallClock();
    QVERIFY(!text.isEmpty());
    QVERIFY2(vm.formatTime(vm.wallClockMs()).startsWith(text.left(8)),
             qPrintable(QStringLiteral("当前时刻文本与格式化结果不一致: %1").arg(text)));
}

void TestViewModel::directoryListing()
{
    UiViewModel vm;

    // 目录列举：子目录、*.json 项目文件与上级目录。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("子目录"))));
    QFile json(dir.filePath(QStringLiteral("项目.lsproj")));
    QVERIFY(json.open(QIODevice::WriteOnly));
    json.write("{}");
    json.close();
    QFile other(dir.filePath(QStringLiteral("说明.txt")));
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write("x");
    other.close();

    const QVariantMap info = vm.listDirectory(dir.path());
    QCOMPARE(info.value(QStringLiteral("path")).toString(), QDir(dir.path()).absolutePath());
    QVERIFY(info.value(QStringLiteral("exists")).toBool());
    QVERIFY(!info.value(QStringLiteral("parent")).toString().isEmpty());

    const QVariantList dirs = info.value(QStringLiteral("dirs")).toList();
    QCOMPARE(dirs.size(), 1);
    QCOMPARE(dirs.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("子目录"));

    // 只有 json 算项目文件，其它后缀不进文件列表。
    const QVariantList files = info.value(QStringLiteral("files")).toList();
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("项目.lsproj"));

    // 不存在的目录也返回同样的结构（清单为空）。
    const QVariantMap missing = vm.listDirectory(dir.filePath(QStringLiteral("没有这个目录")));
    QVERIFY(!missing.value(QStringLiteral("exists")).toBool());
    QVERIFY(missing.value(QStringLiteral("dirs")).toList().isEmpty());
    QVERIFY(missing.value(QStringLiteral("files")).toList().isEmpty());

    // 保存后当前项目路径被记住：默认目录就是它所在的文件夹。
    const QString saved = dir.filePath(QStringLiteral("已保存.lsproj"));
    QVERIFY(vm.newProject(QStringLiteral("目录测试项目")));
    QVERIFY(vm.saveProject(saved));
    QCOMPARE(vm.currentProjectPath(), saved);
    QCOMPARE(vm.defaultProjectDirectory(), QDir(dir.path()).absolutePath());
}

void TestViewModel::drivesAndDefaultDirectory()
{
    // 没有项目时：项目卡片上的按钮全部禁用。
    UiViewModel empty;
    QVERIFY(!empty.hasProject());

    // 盘符列表：文件浏览窗口用它切换驱动器。
    UiViewModel vm;
    const QVariantList drives = vm.availableDrives();
    QVERIFY2(!drives.isEmpty(), "没有可用盘符");
    for (const QVariant &entry : drives) {
        const QVariantMap drive = entry.toMap();
        QVERIFY(!drive.value(QStringLiteral("name")).toString().isEmpty());
        QVERIFY(drive.value(QStringLiteral("path")).toString().endsWith(QStringLiteral(":/")));
    }

    // 配置文件：默认项目保存目录写在 ini 里，新实例读回同一个目录。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString iniPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("lightshow.ini"));
    qputenv("LIGHTSHOW_CONFIG", iniPath.toLocal8Bit());

    QVERIFY(vm.setDefaultProjectDirectory(dir.path()));
    QCOMPARE(vm.defaultProjectDirectory(), QDir(dir.path()).absolutePath());
    QVERIFY(QFile::exists(iniPath));
    QVERIFY(QFileInfo(iniPath).size() > 0);

    // 新实例按配置文件取默认目录。
    UiViewModel reloaded;
    QCOMPARE(reloaded.defaultProjectDirectory(), QDir(dir.path()).absolutePath());
    QCOMPARE(reloaded.configFilePath(), iniPath);

    // 指向不存在目录的配置不生效，回退到默认推导。
    QVERIFY(vm.setDefaultProjectDirectory(QDir(dir.path()).filePath(QStringLiteral("没有"))) == false);

    qunsetenv("LIGHTSHOW_CONFIG");

    // 对话框只把 URL 交给后端：路径转换与读写都在 C++ 侧完成。
    QVERIFY(vm.newProject(QStringLiteral("URL 测试项目")));
    const QString projectPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("打开测试.lsproj"));
    QVERIFY(vm.saveProjectUrl(QUrl::fromLocalFile(projectPath)));
    QCOMPARE(vm.currentProjectPath(), projectPath);
    QVERIFY(QFile::exists(projectPath));

    const QString otherPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("另存测试.lsproj"));
    QVERIFY(vm.saveProjectUrl(QUrl::fromLocalFile(otherPath)));
    QCOMPARE(vm.currentProjectPath(), otherPath);
    QVERIFY(QFile::exists(otherPath));

    QVERIFY(vm.openProjectUrl(QUrl::fromLocalFile(projectPath)));
    QCOMPARE(vm.currentProjectPath(), projectPath);

    // 默认目录同样走 URL 接口：配置文件由后端写入。
    const QString iniPath2 = QDir(dir.path()).absoluteFilePath(QStringLiteral("lightshow2.ini"));
    qputenv("LIGHTSHOW_CONFIG", iniPath2.toLocal8Bit());
    QVERIFY(vm.setDefaultProjectDirectoryUrl(QUrl::fromLocalFile(dir.path())));
    QCOMPARE(vm.defaultProjectDirectory(), QDir(dir.path()).absolutePath());
    QVERIFY(QFile::exists(iniPath2));
    qunsetenv("LIGHTSHOW_CONFIG");

    // 路径与 URL 的互转由后端负责，QML 不再自己拼 URL。
    QCOMPARE(vm.localFileUrl(dir.path()), QUrl::fromLocalFile(dir.path()));
    QCOMPARE(vm.localFilePath(QUrl::fromLocalFile(dir.path())), dir.path());

    // 另存为的默认文件名：项目名 + .json。
    QCOMPARE(vm.defaultSaveFileUrl(),
             QUrl::fromLocalFile(QDir(dir.path()).absoluteFilePath(QStringLiteral("URL 测试项目.lsproj"))));

    // 目录 + 文件名保存：路径拼接与 .json 后缀都在后端。
    QVERIFY(vm.saveProjectInDirectory(dir.path(), QStringLiteral("新建项目")));
    QCOMPARE(vm.currentProjectPath(),
             QDir(dir.path()).absoluteFilePath(QStringLiteral("新建项目.lsproj")));
    QVERIFY(QFile::exists(QDir(dir.path()).absoluteFilePath(QStringLiteral("新建项目.lsproj"))));

    // 目录不存在时失败并给出错误信息。
    QVERIFY(!vm.saveProjectInDirectory(QDir(dir.path()).filePath(QStringLiteral("没有")),
                                       QStringLiteral("x.lsproj")));
    QVERIFY(!vm.lastError().isEmpty());
}

void TestViewModel::closeProject()
{
    UiViewModel vm;
    QVERIFY(vm.newProject(QStringLiteral("待关闭项目")));
    QVERIFY(vm.hasProject());
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    QCOMPARE(vm.queues().size(), 1);

    // 关闭项目：属性清空、队列清空、当前项目路径一起清掉。
    vm.closeProject();
    QVERIFY(!vm.hasProject());
    QVERIFY(vm.queues().isEmpty());
    QVERIFY(vm.currentProjectPath().isEmpty());
    QCOMPARE(vm.projectName(), QStringLiteral("未加载项目"));
    QVERIFY(vm.projectProperty(QStringLiteral("name")).toString().isEmpty());

    // 关闭后不能再改项目属性（没有项目可改）。
    QVERIFY(!vm.setProjectProperties({{QStringLiteral("name"), QStringLiteral("改名字")}}));
    QVERIFY(!vm.addQueue(QStringLiteral("light")));
}

/**
 * 音视频播放事件插件的 16 张卡片进入调色板：
 * 名称与指令表一致、按 guid 1~16 排列，并可放进「音视频播放」队列。
 */
void TestViewModel::avPlaybackCardsInPalette()
{
    // 插件要在视图模型之前加载：调色板是在视图模型构造时按当前类型注册表生成的。
    QString error;
    QCOMPARE(ls::EventPluginManager::instance().loadFile(LS_AV_PLAYBACK_PLUGIN_PATH, &error), 1);

    UiViewModel vm;
    const QVariantList palette = vm.palette();
    QStringList avTypes;
    QStringList avNames;
    QStringList avCardIds;
    for (const QVariant &entry : palette) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("category")).toString() != QStringLiteral("音视频"))
            continue;
        const QString typeId = item.value(QStringLiteral("typeId")).toString();
        if (!typeId.startsWith(QStringLiteral("av.cmd.")))
            continue;
        avTypes.append(typeId);
        avNames.append(item.value(QStringLiteral("name")).toString());
        avCardIds.append(item.value(QStringLiteral("cardId")).toString());
    }

    // 16 张卡片，名称与设备指令表一致。
    QCOMPARE(avTypes.size(), 16);
    QCOMPARE(avNames.first(), QStringLiteral("加载文件"));
    QCOMPARE(avNames.last(), QStringLiteral("列表模式"));
    // 卡片 id 是标准全局唯一 ID（UUID）：不重复、不是序号。
    QSet<QString> uniqueCardIds;
    for (const QString &cardId : avCardIds) {
        QVERIFY2(!QUuid::fromString(cardId).isNull(), qPrintable(cardId));
        QVERIFY2(!uniqueCardIds.contains(cardId), qPrintable(cardId));
        uniqueCardIds.insert(cardId);
    }

    // 卡片能放进「音视频播放」队列。
    QVERIFY(vm.newProject(QStringLiteral("音视频卡片测试")));
    QVERIFY(vm.addQueue(QStringLiteral("av")));
    const QString queueId = vm.queues().first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.canAddEvent(queueId, avTypes.first()));
    QVERIFY(vm.addEvent(queueId, avTypes.first(), 0));
    QCOMPARE(vm.queues().first().toMap().value(QStringLiteral("events")).toList().size(), 1);

    // 事件实例 id 是标准全局唯一 ID（UUID）：直接生成，不用统计前面的事件。
    const QVariantList events = vm.queues().first().toMap()
                                    .value(QStringLiteral("events")).toList();
    const QString eventId = events.first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY2(!QUuid::fromString(eventId).isNull(), qPrintable(eventId));
    QVERIFY(vm.addEvent(queueId, avTypes.first(), 0));
    const QVariantList events2 = vm.queues().first().toMap()
                                     .value(QStringLiteral("events")).toList();
    QVERIFY(events2.first().toMap().value(QStringLiteral("id")).toString()
            != events2.last().toMap().value(QStringLiteral("id")).toString());

    // 调色板带卡片 id：插件配置的标准全局唯一 ID。
    for (const QVariant &entry : palette) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("typeId")).toString() == avTypes.first())
            QCOMPARE(item.value(QStringLiteral("cardId")).toString(), avCardIds.first());
    }

    // 内置类型的事件实例 id 同样是标准全局唯一 ID。
    QVERIFY(vm.addQueue(QStringLiteral("light")));
    const QString lightQueueId = vm.queues().last().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(vm.addEvent(lightQueueId, QStringLiteral("light"), 0));
    const QString lightEventId = vm.queues().last().toMap()
                                     .value(QStringLiteral("events")).toList().first().toMap()
                                     .value(QStringLiteral("id")).toString();
    QVERIFY2(!QUuid::fromString(lightEventId).isNull(), qPrintable(lightEventId));

    ls::EventPluginManager::instance().clear();
}

QTEST_GUILESS_MAIN(TestViewModel)
#include "tst_viewmodel.moc"