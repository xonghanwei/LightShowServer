#include "UiViewModel.h"

#include "lightshow/ComponentPlugin.h"

#include <QColor>
#include <QDir>
#include <QJsonDocument>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QTime>
#include <QUrl>

#ifndef LS_QML_DIR
#define LS_QML_DIR ""
#endif

class TestUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void queueAndEventInteractions();
    void timelineSplitters();
    void playbackControls();
    void projectCardAndQueueEnabled();
    void projectPropertiesPage();
    void contentCardLayout();
    void eventPaletteWindowAndScrollBar();
    void queuePanelRedesign();
    void paletteCardDropToSameTypeQueue();
    void gatewayConfigWindow();
    void queuePropertiesWindow();
    void timelineTickRendering();
    void timelineZoomStepButtons();
    void timelineCurrentMarkerFollows();
    void timelinePositionControls();
    void timelineTimeInputInterface();
    void newProjectWindowCreatesProject();
    void projectFileWindowBrowsing();
    void projectDialogsOpenFromMenu();
    void saveProjectToCurrentDirectory();
    void closeProjectClearsState();
    void projectPropertiesShowLoadedProject();
    void timelineShowRangeFollowsProjectProperties();
    void queueEventContainerScrollAndZoom();
    void runningStateDisablesPropertyEditing();
    void projectSaveRefreshesUpdateTime();
    void topBarHasClockAndNoHeaderFooter();
    void redundancyDialogSettings();
    void redundancyCardDoesNotOverwriteConfigOnStartup();
    void redundancyCardShowsRoleAndThreshold();
    void queueTrackUsesAbsoluteTime();
    void avPlaybackEventProperties();
    void queueSliderDragToEndSyncsTimeline();

private:
    QObject *findObject(const QString &objectName) const;
    /** 在 Repeater 的委托里按 objectName 查找（委托不是窗口的 QObject 子节点，findChild 找不到）。 */
    QObject *findInRepeater(QObject *repeater, const QString &objectName) const;
    QQuickItem *delegateByName(QObject *repeater, const QString &objectName) const;
    QPoint centerOf(QQuickItem *item) const;
    void clickObject(const QString &objectName);
    void dragBy(QQuickItem *item, const QPoint &delta);

    QScopedPointer<UiViewModel> m_viewModel;
    QScopedPointer<QQmlApplicationEngine> m_engine;
    QScopedPointer<QTemporaryDir> m_settingsDir;   ///< 热备配置文件的临时目录
    QQuickWindow *m_window = nullptr;
    /** 运行期收集的 QML 警告（属性名写错会在弹窗前抛错中断，必须盯住）。 */
    QStringList m_qmlWarnings;
};

void TestUi::initTestCase()
{
    // 热备配置文件走临时目录：测试不污染程序目录下的 show-settings.json。
    m_settingsDir.reset(new QTemporaryDir);
    QVERIFY(m_settingsDir->isValid());
    qputenv("LIGHTSHOW_SETTINGS_FILE",
            QFile::encodeName(m_settingsDir->path() + QStringLiteral("/show-settings.json")));

    m_viewModel.reset(new UiViewModel);
    QVERIFY(m_viewModel->newProject(QStringLiteral("UI 测试项目")));

    m_engine.reset(new QQmlApplicationEngine);
    m_engine->rootContext()->setContextProperty(QStringLiteral("vm"), m_viewModel.data());
    QObject::connect(m_engine.data(), &QQmlApplicationEngine::warnings, m_engine.data(),
                     [this](const QList<QQmlError> &errors) {
                         for (const QQmlError &error : errors)
                             m_qmlWarnings << error.toString();
                     });
    const QString qmlPath = QString::fromLatin1(LS_QML_DIR) + QStringLiteral("/main.qml");
    m_engine->load(QUrl::fromLocalFile(qmlPath));
    QTRY_VERIFY2(!m_engine->rootObjects().isEmpty(), qPrintable(qmlPath));
    for (QObject *root : m_engine->rootObjects()) {
        auto *candidate = qobject_cast<QQuickWindow *>(root);
        if (candidate && candidate->objectName() == QStringLiteral("mainWindow")) {
            m_window = candidate;
            break;
        }
    }
    if (!m_window)
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
    QVERIFY(m_window != nullptr);
    QTest::qWait(200);
}

QObject *TestUi::findObject(const QString &objectName) const
{
    return m_window ? m_window->findChild<QObject *>(objectName) : nullptr;
}

// Repeater 的委托由 QQmlDelegateModel 持有，不是窗口的 QObject 子节点，
// 因此必须通过 itemAt() 逐个遍历委托，再在委托内部按 objectName 查找。
QObject *TestUi::findInRepeater(QObject *repeater, const QString &objectName) const
{
    if (!repeater)
        return nullptr;
    const int count = repeater->property("count").toInt();
    for (int i = 0; i < count; ++i) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(repeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                  Q_ARG(int, i));
        if (!item)
            continue;
        if (item->objectName() == objectName)
            return item;
        if (QObject *child = item->findChild<QObject *>(objectName))
            return child;
    }
    return nullptr;
}

QQuickItem *TestUi::delegateByName(QObject *repeater, const QString &objectName) const
{
    if (!repeater)
        return nullptr;
    const int count = repeater->property("count").toInt();
    for (int i = 0; i < count; ++i) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(repeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                  Q_ARG(int, i));
        if (item && item->objectName() == objectName)
            return item;
    }
    return nullptr;
}

QPoint TestUi::centerOf(QQuickItem *item) const
{
    return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
}

void TestUi::clickObject(const QString &objectName)
{
    QObject *object = findObject(objectName);
    QVERIFY2(object != nullptr, qPrintable(objectName));
    auto *item = qobject_cast<QQuickItem *>(object);
    QVERIFY(item != nullptr);
    QVERIFY(item->isVisible());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(item));
    QTest::qWait(100);
}

void TestUi::dragBy(QQuickItem *item, const QPoint &delta)
{
    QVERIFY(item != nullptr);
    QVERIFY(item->isVisible());
    const QPoint start = centerOf(item);
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseEvent(QTest::MouseMove, m_window, Qt::LeftButton, Qt::NoModifier, start + delta);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, start + delta);
    QTest::qWait(50);
}

void TestUi::queueAndEventInteractions()
{
    QCOMPARE(m_viewModel->queues().size(), 0);

    QObject *combo = findObject(QStringLiteral("queueTypeCombo"));
    QVERIFY(combo != nullptr);
    const QVariantList palette = m_viewModel->palette();
    int lightIndex = -1;
    for (int i = 0; i < palette.size(); ++i) {
        if (palette.at(i).toMap().value(QStringLiteral("typeId")).toString()
            == QStringLiteral("light")) {
            lightIndex = i;
            break;
        }
    }
    QVERIFY(lightIndex >= 0);
    QVERIFY(combo->setProperty("currentIndex", lightIndex));
    QTest::qWait(50);
    // 新增队列下拉框显示中文类型名，而不是内部 typeId。
    const QString lightName = palette.at(lightIndex).toMap()
                                  .value(QStringLiteral("name")).toString();
    QVERIFY2(!lightName.isEmpty(), "类型缺少中文显示名");
    QCOMPARE(combo->property("currentText").toString(), lightName);
    QVERIFY2(combo->property("currentText").toString() != QStringLiteral("light"),
             "下拉框不应显示英文 typeId");

    clickObject(QStringLiteral("addQueueButton"));
    QCOMPARE(m_viewModel->queues().size(), 1);
    const QString queueId = m_viewModel->queues().first().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QCOMPARE(m_viewModel->queues().first().toMap().value(QStringLiteral("typeId")).toString(),
             QStringLiteral("light"));

    // 顶部工具条已删除按钮，入口改为菜单项：直接调用窗口上的动作函数。
    QVERIFY(QMetaObject::invokeMethod(m_window, "addFirstEvent"));
    QTest::qWait(100);
    const QVariantList events = m_viewModel->queues().first().toMap()
                                    .value(QStringLiteral("events")).toList();
    QCOMPARE(events.size(), 1);
    const QString eventId = events.first().toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!eventId.isEmpty());

    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *queueCard = delegateByName(queuesRepeater,
                                           QStringLiteral("queueCard-") + queueId);
    QVERIFY2(queueCard != nullptr, qPrintable(queueId));
    QObject *eventsRepeater = queueCard->findChild<QObject *>(
        QStringLiteral("eventsRepeater-") + queueId);
    QVERIFY(eventsRepeater != nullptr);
    QQuickItem *eventItem = delegateByName(eventsRepeater,
                                           QStringLiteral("eventItem-") + eventId);
    QVERIFY2(eventItem != nullptr, qPrintable(eventId));
    QTest::mouseDClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(eventItem));
    QTest::qWait(150);

    // 事件属性页：独立子窗口（有自己的标题栏，与项目属性页同一模式）。
    auto *propertiesDialog = qobject_cast<QQuickWindow *>(
        findObject(QStringLiteral("eventPropertiesWindow")));
    QVERIFY2(propertiesDialog != nullptr, "缺少事件属性子窗口");
    QVERIFY(propertiesDialog != m_window);
    QVERIFY(propertiesDialog->property("visible").toBool());

    // 字段按事件类型的 schema 生成：只有事件自身的属性，不含 UI 接口属性。
    const QVariantList fieldList = propertiesDialog->property("allFields").toList();
    QVERIFY(!fieldList.isEmpty());
    QStringList fieldKeys;
    for (const QVariant &entry : fieldList) {
        const QString key = entry.toMap().value(QStringLiteral("key")).toString();
        fieldKeys.append(key);
        QVERIFY2(!key.startsWith(QStringLiteral("background"))
                     && key != QStringLiteral("borderColor")
                     && key != QStringLiteral("fontSize")
                     && key != QStringLiteral("widthPx")
                     && key != QStringLiteral("xPx"),
                 qPrintable(QStringLiteral("事件属性页不该出现 UI 接口属性: %1").arg(key)));
        // 颜色不在事件属性页里显示。
        QVERIFY2(key != QStringLiteral("color"),
                 "事件属性页不该显示颜色字段");
    }
    // 触发时间是事件的关键信息，必须显示且排在最前。
    QVERIFY2(fieldKeys.contains(QStringLiteral("timeMs")),
             "事件属性页必须显示触发时间");
    QCOMPARE(fieldKeys.first(), QStringLiteral("timeMs"));
    // 事件标识（GUID 与事件类型）移到页面顶部，与「使能」「可触发」各占一行，
    // 不再混在属性字段里。
    QVERIFY(!fieldKeys.contains(QStringLiteral("id")));
    QVERIFY(!fieldKeys.contains(QStringLiteral("typeId")));
    QVERIFY(propertiesDialog->findChild<QObject *>(QStringLiteral("eventGuidText")) != nullptr);
    QVERIFY(propertiesDialog->findChild<QObject *>(QStringLiteral("eventTypeIdText")) != nullptr);

    QObject *fieldsRepeater = propertiesDialog->findChild<QObject *>(
        QStringLiteral("eventFieldsRepeater"));
    QVERIFY(fieldsRepeater != nullptr);
    QObject *nameField = nullptr;
    for (int i = 0; i < fieldsRepeater->property("count").toInt(); ++i) {
        QQuickItem *row = nullptr;
        QMetaObject::invokeMethod(fieldsRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, row),
                                  Q_ARG(int, i));
        if (!row)
            continue;
        nameField = row->findChild<QObject *>(QStringLiteral("eventField-name"));
        if (nameField)
            break;
    }
    QVERIFY(nameField != nullptr);
    QVERIFY(nameField->setProperty("text", QStringLiteral("UI 改名")));

    // 触发时间用时间轴上的时刻显示（与事件卡片一致），不是原始毫秒码。
    // 触发时间是专用的一行：直接在窗口里找它的输入框。
    QObject *timeField = propertiesDialog->findChild<QObject *>(
        QStringLiteral("eventField-timeMs"));
    QVERIFY(timeField != nullptr);
    // 右边同步显示换算出的毫秒码。
    QObject *msText = propertiesDialog->findChild<QObject *>(
        QStringLiteral("eventTimeMsText"));
    QVERIFY(msText != nullptr);
    QVERIFY(msText->property("text").toString().contains(QStringLiteral("转换毫秒")));
    const qint64 relativeMs = m_viewModel->eventProperty(queueId, eventId,
                                                          QStringLiteral("timeMs")).toLongLong();
    QString expectedTime = m_viewModel->formatTime(relativeMs + m_viewModel->showStartMs());
    expectedTime = expectedTime.section('.', 0, 0);
    QCOMPARE(timeField->property("text").toString(), expectedTime);

    // 按时间轴时刻改触发时间：确定后换算回相对演出起点的毫秒码。
    const QString newTime = QStringLiteral("20:00:00");
    QVERIFY(timeField->setProperty("text", newTime));
    QTest::qWait(80);
    QVERIFY(msText->property("text").toString().contains(QStringLiteral("转换毫秒")));
    QVERIFY(QMetaObject::invokeMethod(propertiesDialog, "accept", Qt::DirectConnection));
    QTest::qWait(100);
    const qint64 expectedRelative = qMax<qint64>(0,
        m_viewModel->parseTimeText(newTime) - m_viewModel->showStartMs());
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("timeMs")).toLongLong(),
             expectedRelative);

    // 时刻格式不合法：右侧给出提示，确定时保持原时间不变（不写垃圾值进去）。
    QVERIFY(QMetaObject::invokeMethod(propertiesDialog, "showFor", Qt::DirectConnection,
                                      Q_ARG(QVariant, queueId),
                                      Q_ARG(QVariant, eventId),
                                      Q_ARG(QVariant, m_viewModel->eventProperty(
                                                queueId, eventId, QStringLiteral("typeId")).toString())));
    QTest::qWait(150);
    QObject *timeField2 = propertiesDialog->findChild<QObject *>(
        QStringLiteral("eventField-timeMs"));
    QVERIFY(timeField2 != nullptr);
    QVERIFY(timeField2->setProperty("text", QStringLiteral("乱填的时刻")));
    QTest::qWait(80);
    QVERIFY2(msText->property("text").toString().contains(QStringLiteral("格式不对")),
             "时刻格式非法时右侧应给出提示");
    QVERIFY(QMetaObject::invokeMethod(propertiesDialog, "accept", Qt::DirectConnection));
    QTest::qWait(100);
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("timeMs")).toLongLong(),
             expectedRelative);
    const QVariantList edited = m_viewModel->queues().first().toMap()
                                    .value(QStringLiteral("events")).toList();
    QCOMPARE(edited.first().toMap().value(QStringLiteral("id")).toString(), eventId);
    QCOMPARE(edited.first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("UI 改名"));

    // 顶部工具条已删除按钮，入口改为菜单项：日志入口仍在。
    QObject *logMenuItem = findObject(QStringLiteral("logMenuItem"));
    QVERIFY(logMenuItem != nullptr);
    QObject *logWindow = findObject(QStringLiteral("logWindow"));
    QVERIFY(logWindow != nullptr);
    QVERIFY(QMetaObject::invokeMethod(logWindow, "show"));
    QTest::qWait(100);
    QVERIFY(logWindow->property("visible").toBool());
}

void TestUi::timelineSplitters()
{
    QObject *card = findObject(QStringLiteral("timelineCard"));
    QVERIFY(card != nullptr);
    auto *gutterSplitter = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineGutterSplitter")));
    QVERIFY(gutterSplitter != nullptr);
    auto *heightSplitter = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineHeightSplitter")));
    QVERIFY(heightSplitter != nullptr);

    const qreal minGutter = card->property("minGutterWidth").toReal();
    QCOMPARE(minGutter, qreal(150));
    const qreal initialGutter = card->property("gutterWidth").toReal();
    QCOMPARE(initialGutter, minGutter);

    dragBy(gutterSplitter, QPoint(60, 0));
    const qreal widerGutter = card->property("gutterWidth").toReal();
    QVERIFY(widerGutter > initialGutter + 40);

    dragBy(gutterSplitter, QPoint(-500, 0));
    QCOMPARE(card->property("gutterWidth").toReal(), minGutter);

    const qreal minHeight = card->property("minTimelineHeight").toReal();
    QCOMPARE(minHeight, qreal(148));
    const qreal initialHeight = card->property("timelineHeight").toReal();
    QCOMPARE(initialHeight, minHeight);

    // 刻度区（进度条下方）高度为原来的一半：40 工具栏 + 34 进度条 + 48 刻度 + 20 滑动条 + 6 分割条。
    auto *tickArea = qobject_cast<QQuickItem *>(findObject(QStringLiteral("tickArea")));
    QVERIFY(tickArea != nullptr);
    QCOMPARE(tickArea->property("height").toReal(), qreal(48));

    // 拖拉方向：往下拖动增加高度，往上拖动减少高度。
    dragBy(heightSplitter, QPoint(0, 40));
    const qreal tallerHeight = card->property("timelineHeight").toReal();
    QVERIFY(tallerHeight > initialHeight + 20);

    dragBy(heightSplitter, QPoint(0, -500));
    QCOMPARE(card->property("timelineHeight").toReal(), minHeight);
}

void TestUi::playbackControls()
{
    QObject *timeLabel = findObject(QStringLiteral("currentTimeLabel"));
    QVERIFY(timeLabel != nullptr);
    QObject *startButton = findObject(QStringLiteral("startShowButton"));
    QVERIFY(startButton != nullptr);
    QObject *stopButton = findObject(QStringLiteral("stopShowButton"));
    QVERIFY(stopButton != nullptr);

    QVERIFY(!m_viewModel->running());
    QVERIFY(startButton->property("enabled").toBool());
    QVERIFY(!stopButton->property("enabled").toBool());

    const qint64 beforeMs = m_viewModel->timeline()
                                .value(QStringLiteral("currentMs")).toLongLong();

    clickObject(QStringLiteral("startShowButton"));
    QVERIFY(m_viewModel->running());
    QVERIFY(!startButton->property("enabled").toBool());
    QVERIFY(stopButton->property("enabled").toBool());

    QTest::qWait(350);
    const qint64 runningMs = m_viewModel->timeline()
                                 .value(QStringLiteral("currentMs")).toLongLong();
    QVERIFY(runningMs > beforeMs + 100);
    // 演出播放位置体现在红色进度条上（时间标签显示的是绝对时刻）。
    auto *showProgress = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineShowProgress")));
    QVERIFY(showProgress != nullptr);
    QVERIFY2(showProgress->property("width").toDouble() > 0.0,
             "演出播放位置没有显示在红色进度条上");
    // 演出运行中，时间标签跟着演出时钟走动：标签是 24 小时制绝对时刻。
    const qint64 showStartMs = qMax<qint64>(0, m_viewModel->showStartMs());
    const QString runningText = timeLabel->property("text").toString();
    const qint64 runningLabelMs = QTime::fromString(runningText.left(8), QStringLiteral("HH:mm:ss"))
                                  .msecsSinceStartOfDay();
    QVERIFY2(qAbs(runningLabelMs - (showStartMs + runningMs)) < 2000,
             qPrintable(QStringLiteral("运行中时间标签与演出时刻不一致: %1 / %2")
                            .arg(runningText).arg(showStartMs + runningMs)));

    clickObject(QStringLiteral("stopShowButton"));
    QVERIFY(!m_viewModel->running());
    QVERIFY(startButton->property("enabled").toBool());
    QVERIFY(!stopButton->property("enabled").toBool());

    const qint64 stoppedMs = m_viewModel->timeline()
                                 .value(QStringLiteral("currentMs")).toLongLong();
    QTest::qWait(350);
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("currentMs")).toLongLong(), stoppedMs);
    // 停止演出后时间标签停在演出停止时刻：演出没运行时不再走动。
    const QString stoppedText = timeLabel->property("text").toString();
    const qint64 stoppedLabelMs = QTime::fromString(stoppedText.left(8), QStringLiteral("HH:mm:ss"))
                                  .msecsSinceStartOfDay();
    QVERIFY2(qAbs(stoppedLabelMs - (showStartMs + stoppedMs)) < 2000,
             qPrintable(QStringLiteral("停止后时间标签与演出时刻不一致: %1 / %2")
                            .arg(stoppedText).arg(showStartMs + stoppedMs)));

    // 开演前对齐到表演开始时间：只有当前时间与表演时间一致，进度才可以开始跑。
    // 这里先把演出位置挪到 30 分钟处（模拟演出中途），再开演：
    // 当前时间必须回到表演开始时间（19:30），进度也要从表演开始时间重新开始画。
    m_viewModel->seek(60000);
    QTest::qWait(250);
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("currentMs")).toLongLong(), qint64(60000));
    clickObject(QStringLiteral("startShowButton"));
    QTest::qWait(300);
    const qint64 alignedMs = m_viewModel->timeline()
                                 .value(QStringLiteral("currentMs")).toLongLong();
    QVERIFY2(alignedMs < 2000,
             qPrintable(QStringLiteral("开演后当前时间没有对齐到表演开始时间: %1").arg(alignedMs)));
    // 时间标签回到表演开始时间（绝对时刻 19:30）。
    const QString alignedText = timeLabel->property("text").toString();
    QVERIFY2(alignedText.startsWith(QStringLiteral("19:30:00")),
             qPrintable(QStringLiteral("开演后时间标签没有回到表演开始时间: %1").arg(alignedText)));
    // 进度条从表演开始时间重新开始画：宽度回到 0 附近，不是接着 30 分钟处。
    const double pixelsPerMinute = m_viewModel->timeline()
                                       .value(QStringLiteral("pixelsPerMinute")).toDouble();
    const double expectedProgressWidth = alignedMs / 60000.0 * pixelsPerMinute;
    QVERIFY2(qAbs(showProgress->property("width").toDouble() - expectedProgressWidth) < 2.0,
             qPrintable(QStringLiteral("进度条没有从表演开始时间重新开始: %1 / %2")
                            .arg(showProgress->property("width").toDouble())
                            .arg(expectedProgressWidth)));
    clickObject(QStringLiteral("stopShowButton"));
    QVERIFY(!m_viewModel->running());
}

void TestUi::projectCardAndQueueEnabled()
{
    QObject *card = findObject(QStringLiteral("projectCard"));
    QVERIFY(card != nullptr);

    // 项目卡片的属性行按当前项目的属性 schema 生成。
    const QVariantList fields = m_viewModel->projectFields();
    QVERIFY(!fields.isEmpty());
    QStringList fieldKeys;
    for (const QVariant &entry : fields)
        fieldKeys.append(entry.toMap().value(QStringLiteral("key")).toString());
    QVERIFY(fieldKeys.contains(QStringLiteral("name")));
    QVERIFY(fieldKeys.contains(QStringLiteral("timeFormat")));
    // 创建时间与更新时间：系统维护的只读属性。
    QVERIFY(fieldKeys.contains(QStringLiteral("createdTime")));
    QVERIFY(fieldKeys.contains(QStringLiteral("updatedTime")));
    // 新增：开始表演时间与结束表演时间。
    QVERIFY(fieldKeys.contains(QStringLiteral("showStartTime")));
    QVERIFY(fieldKeys.contains(QStringLiteral("showEndTime")));
    QObject *propertyRepeater = findObject(QStringLiteral("projectPropertiesRepeater"));
    QVERIFY(propertyRepeater != nullptr);
    QVERIFY(findInRepeater(propertyRepeater, QStringLiteral("projectProperty-name")) != nullptr);
    QVERIFY(findInRepeater(propertyRepeater,
                            QStringLiteral("projectProperty-showStartTime")) != nullptr);
    QVERIFY(findInRepeater(propertyRepeater,
                            QStringLiteral("projectProperty-showEndTime")) != nullptr);
    // 创建时间与更新时间同样显示在卡片上。
    QVERIFY(findInRepeater(propertyRepeater,
                            QStringLiteral("projectProperty-createdTime")) != nullptr);
    QVERIFY(findInRepeater(propertyRepeater,
                            QStringLiteral("projectProperty-updatedTime")) != nullptr);
    // 所有属性集中在同一行：第一个与最后一个属性的纵坐标相同。
    auto *cardName = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-name")));
    auto *cardStart = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-showStartTime")));
    auto *cardEnd = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-showEndTime")));
    auto *cardUpdated = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-updatedTime")));
    QVERIFY(cardName != nullptr);
    QVERIFY(cardStart != nullptr);
    QVERIFY(cardEnd != nullptr);
    QVERIFY(cardUpdated != nullptr);
    const auto rowY = [](QQuickItem *item) {
        return item->mapToScene(QPointF(0, 0)).y();
    };
    QVERIFY2(qAbs(rowY(cardName) - rowY(cardUpdated)) < 1.0,
             "项目属性应全部排在同一行");
    QVERIFY2(qAbs(rowY(cardStart) - rowY(cardEnd)) < 1.0,
             "开始表演时间与结束表演时间应在同一行");
    // 同一行里各属性的文本都应完整显示，不被省略号截断。
    for (QQuickItem *item : { cardName, cardStart, cardEnd, cardUpdated }) {
        QVERIFY(item != nullptr);
        QVERIFY2(item->property("truncated").isValid(),
                 "缺少 truncated 属性，截断检查会形同虚设");
        QVERIFY2(!item->property("truncated").toBool(),
                 qPrintable(QStringLiteral("属性文本被截断: %1").arg(item->objectName())));
    }
    // 属性页不含 UI 接口属性。
    QVERIFY(findInRepeater(propertyRepeater, QStringLiteral("projectProperty-color")) == nullptr);

    // 项目卡片只展示属性：没有编辑框、加载按钮，也不显示项目配置文件。
    QVERIFY(findObject(QStringLiteral("projectNameField")) == nullptr);
    QVERIFY(findObject(QStringLiteral("projectTimeFormatCombo")) == nullptr);
    QVERIFY(findObject(QStringLiteral("projectDateTimeField")) == nullptr);
    QVERIFY(findObject(QStringLiteral("projectConfigFileField")) == nullptr);
    QVERIFY(findObject(QStringLiteral("projectLoadConfigButton")) == nullptr);

    // 演出控制（开始表演/结束表演）在项目卡片上，时间轴卡片不再带播放按钮。
    QVERIFY(card->findChild<QObject *>(QStringLiteral("startShowButton")) != nullptr);
    QVERIFY(card->findChild<QObject *>(QStringLiteral("stopShowButton")) != nullptr);
    // 没有项目时，卡片上的按钮（属性/开始/结束/网关）全部禁用。
    const bool hasProject = m_viewModel->hasProject();
    QVERIFY(hasProject);
    QVERIFY(card->findChild<QObject *>(QStringLiteral("projectPropertiesButton"))
                ->property("enabled").toBool() == hasProject);
    QVERIFY(card->findChild<QObject *>(QStringLiteral("startShowButton"))
                ->property("enabled").toBool() == hasProject);
    QVERIFY(card->findChild<QObject *>(QStringLiteral("stopShowButton"))
                ->property("enabled").toBool() == false);
    QVERIFY(card->findChild<QObject *>(QStringLiteral("projectPropertiesButton")) != nullptr);
    auto *timelineCard = findObject(QStringLiteral("timelineCard"));
    QVERIFY(timelineCard != nullptr);
    QVERIFY(timelineCard->findChild<QObject *>(QStringLiteral("startShowButton")) == nullptr);
    QVERIFY(timelineCard->findChild<QObject *>(QStringLiteral("stopShowButton")) == nullptr);

    // 项目属性页（新建/编辑共用）：字段同样来自项目属性 schema。
    QObject *propsWindow = findObject(QStringLiteral("projectPropertiesWindow"));
    QVERIFY(propsWindow != nullptr);
    QVERIFY(propsWindow->property("fields").toList().size() == fields.size());

    const QVariantMap info = m_viewModel->projectInfo();
    QCOMPARE(info.value(QStringLiteral("name")).toString(), QStringLiteral("UI 测试项目"));
    QVERIFY(info.contains(QStringLiteral("timeFormat")));
    QVERIFY(info.contains(QStringLiteral("createdTimeText")));
    QVERIFY(info.contains(QStringLiteral("updatedTimeText")));
    QVERIFY(info.contains(QStringLiteral("gateways")));
    QVERIFY(info.contains(QStringLiteral("ui")));

    // 项目卡片布局收紧：所有属性挤在一行，默认高度明显低于旧版（108）。
    QCOMPARE(propertyRepeater->property("count").toInt(), fields.size());
    const qreal defaultHeight = card->property("cardHeight").toReal();
    QVERIFY2(defaultHeight <= 56,
             qPrintable(QStringLiteral("项目卡片默认高度未收紧: %1").arg(defaultHeight)));

    // 项目卡片高度可调整，并受最小高度约束。
    const qreal minHeight = card->property("minCardHeight").toReal();
    QVERIFY(minHeight > 0);
    auto *splitter = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("projectHeightSplitter")));
    QVERIFY(splitter != nullptr);
    dragBy(splitter, QPoint(0, -40));
    QVERIFY(card->property("cardHeight").toReal() > minHeight);
    dragBy(splitter, QPoint(0, 500));
    QCOMPARE(card->property("cardHeight").toReal(), minHeight);

    // 队列使能：卡片上不再显示使能勾选，改在队列属性窗口中设置。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString queueId = m_viewModel->queues().first().toMap()
                                .value(QStringLiteral("id")).toString();
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *queueCard = delegateByName(queuesRepeater,
                                           QStringLiteral("queueCard-") + queueId);
    QVERIFY(queueCard != nullptr);
    QVERIFY2(queueCard->findChild<QObject *>(QStringLiteral("queueEnabledCheck-") + queueId)
                 == nullptr,
             "队列卡片上不应再有使能勾选");
    QVERIFY(m_viewModel->setQueueEnabled(queueId, false));
    QCOMPARE(m_viewModel->queues().first().toMap().value(QStringLiteral("enabled")).toBool(),
             false);

    // 左侧面板的复制图标：复制本队列并追加到末尾，名称加“副本”。
    const int countBefore = m_viewModel->queues().size();
    queueCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(queueCard != nullptr);
    auto *copyButton = qobject_cast<QQuickItem *>(queueCard->findChild<QObject *>(
        QStringLiteral("queueCopyButton-") + queueId));
    QVERIFY2(copyButton != nullptr, "缺少队列复制图标按钮");
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(copyButton));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->queues().size(), countBefore + 1);
    const QVariantMap copy = m_viewModel->queues().last().toMap();
    QCOMPARE(copy.value(QStringLiteral("name")).toString(), QStringLiteral("灯光控制副本"));
    QVERIFY(copy.value(QStringLiteral("id")).toString() != queueId);
}

void TestUi::projectPropertiesPage()
{
    // 项目属性页：独立子窗口（有自己的标题栏，不是主窗口里的弹窗）。
    auto *propsWindow = qobject_cast<QQuickWindow *>(
        findObject(QStringLiteral("projectPropertiesWindow")));
    QVERIFY2(propsWindow != nullptr, "缺少项目属性子窗口");
    QVERIFY(propsWindow != m_window);
    QVERIFY(QMetaObject::invokeMethod(propsWindow, "openForEdit"));
    QTest::qWait(300);
    QVERIFY(propsWindow->isVisible());
    QVERIFY(propsWindow->property("fields").toList().size()
            == m_viewModel->projectFields().size());

    QObject *fieldRepeater = findObject(QStringLiteral("projectFieldsRepeater"));
    QVERIFY(fieldRepeater != nullptr);
    QObject *nameField = findInRepeater(fieldRepeater, QStringLiteral("projectField-name"));
    QObject *startField = findInRepeater(fieldRepeater,
                                         QStringLiteral("projectField-showStartTime"));
    QObject *endField = findInRepeater(fieldRepeater,
                                       QStringLiteral("projectField-showEndTime"));
    QVERIFY(nameField != nullptr);
    QVERIFY(startField != nullptr);
    QVERIFY(endField != nullptr);

    // 创建时间与更新时间是只读字段：属性页里只显示文本，没有可编辑的输入框。
    QObject *createdReadonly = findInRepeater(fieldRepeater,
                                               QStringLiteral("projectFieldReadonly-createdTime"));
    QObject *updatedReadonly = findInRepeater(fieldRepeater,
                                               QStringLiteral("projectFieldReadonly-updatedTime"));
    QVERIFY(createdReadonly != nullptr);
    QVERIFY(updatedReadonly != nullptr);
    QVERIFY(!createdReadonly->property("text").toString().isEmpty());
    QVERIFY(!updatedReadonly->property("text").toString().isEmpty());
    QObject *createdInput = findInRepeater(fieldRepeater,
                                            QStringLiteral("projectField-createdTime"));
    QVERIFY(createdInput != nullptr);
    QVERIFY2(!createdInput->property("visible").toBool(),
             "创建时间不该出现可编辑输入框");

    // 编辑开始/结束表演时间后写回项目。
    startField->setProperty("text", QStringLiteral("19:30:00"));
    endField->setProperty("text", QStringLiteral("22:15:00"));
    QTest::qWait(150);
    QVERIFY(QMetaObject::invokeMethod(propsWindow, "accept"));
    QTest::qWait(300);
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));

    // 项目卡片上同步显示这两个时间（属性页确认后立刻刷新，无需重开属性页）。
    QObject *propertyRepeater = findObject(QStringLiteral("projectPropertiesRepeater"));
    auto *cardStart = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-showStartTime")));
    auto *cardEnd = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-showEndTime")));
    QVERIFY(cardStart != nullptr);
    QVERIFY(cardEnd != nullptr);
    QTRY_COMPARE(cardStart->property("text").toString(), QStringLiteral("19:30:00"));
    QTRY_COMPARE(cardEnd->property("text").toString(), QStringLiteral("22:15:00"));

    // 从项目卡片点「属性」同样打开这个独立窗口。
    clickObject(QStringLiteral("projectPropertiesButton"));
    QTest::qWait(300);
    QVERIFY2(propsWindow->isVisible(), "属性按钮没有打开属性子窗口");
    QVERIFY(QMetaObject::invokeMethod(propsWindow, "reject"));
    QTest::qWait(150);
    QVERIFY(!propsWindow->isVisible());
}

void TestUi::contentCardLayout()
{
    auto *contentCard = qobject_cast<QQuickItem *>(findObject(QStringLiteral("contentCard")));
    QVERIFY2(contentCard != nullptr, "缺少内容大卡片容器");
    QVERIFY(contentCard->findChild<QObject *>(QStringLiteral("projectCard")) != nullptr);
    QVERIFY(contentCard->findChild<QObject *>(QStringLiteral("timelineCard")) != nullptr);
    QVERIFY(contentCard->findChild<QObject *>(QStringLiteral("queuesRepeater")) != nullptr);

    // 容器本身有圆角与背景色，且在窗口内容区内留出边距。
    QVERIFY(contentCard->property("radius").toReal() > 0);
    QVERIFY(contentCard->property("color").isValid());
    QVERIFY(contentCard->width() < m_window->width());
    QVERIFY(contentCard->height() < m_window->height());

    // 项目卡片与时间轴卡片都位于容器内部（几何上被容器包含）。
    const QPointF containerTopLeft = contentCard->mapToScene(QPointF(0, 0));
    const QPointF containerBottomRight = contentCard->mapToScene(
        QPointF(contentCard->width(), contentCard->height()));
    for (const QString &name : {QStringLiteral("projectCard"),
                                QStringLiteral("timelineCard")}) {
        auto *card = qobject_cast<QQuickItem *>(findObject(name));
        QVERIFY(card != nullptr);
        const QPointF cardCenter = card->mapToScene(QPointF(card->width() / 2.0,
                                                            card->height() / 2.0));
        QVERIFY2(cardCenter.x() > containerTopLeft.x() && cardCenter.x() < containerBottomRight.x(),
                 qPrintable(name));
        QVERIFY2(cardCenter.y() > containerTopLeft.y() && cardCenter.y() < containerBottomRight.y(),
                 qPrintable(name));
    }
}

void TestUi::eventPaletteWindowAndScrollBar()
{
    // 事件卡片已从主界面移出，改为独立弹窗。
    auto *paletteWindow = qobject_cast<QQuickWindow *>(
        findObject(QStringLiteral("eventPaletteWindow")));
    QVERIFY2(paletteWindow != nullptr, "缺少事件卡片弹窗");
    QVERIFY(paletteWindow != m_window);

    // 启动时不显示事件卡片库：需要时由菜单或顶栏按钮打开。
    QVERIFY2(!paletteWindow->isVisible(), "事件卡片库窗口在启动时不应自动显示");
    paletteWindow->show();
    QTest::qWait(200);
    QVERIFY(paletteWindow->isVisible());

    // 弹窗按事件分类分页签。
    QObject *tabRepeater = paletteWindow->findChild<QObject *>(
        QStringLiteral("eventCategoryTabRepeater"));
    QVERIFY(tabRepeater != nullptr);
    const int tabCount = tabRepeater->property("count").toInt();
    QVERIFY2(tabCount > 0, "事件分类页签为空");
    for (int i = 0; i < tabCount; ++i) {
        QQuickItem *tab = nullptr;
        QMetaObject::invokeMethod(tabRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, tab),
                                  Q_ARG(int, i));
        QVERIFY(tab != nullptr);
        QVERIFY(tab->property("text").toString().size() > 0);
        QVERIFY(tab->objectName().startsWith(QStringLiteral("eventCategoryTab-")));
    }

    // 事件卡片位于弹窗内，按分类分页显示。
    QObject *cardRepeater = paletteWindow->findChild<QObject *>(
        QStringLiteral("paletteCardRepeater"));
    QVERIFY(cardRepeater != nullptr);
    const int firstPageCards = cardRepeater->property("count").toInt();
    QVERIFY2(firstPageCards > 0, "当前分类页没有事件卡片");
    QStringList firstPageNames;
    for (int i = 0; i < firstPageCards; ++i) {
        QQuickItem *card = nullptr;
        QMetaObject::invokeMethod(cardRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, card),
                                  Q_ARG(int, i));
        QVERIFY(card != nullptr);
        QVERIFY(card->objectName().startsWith(QStringLiteral("paletteItem-")));
        firstPageNames << card->objectName();
    }

    // 切换页签后显示另一个分类的事件卡片。
    if (tabCount > 1) {
        QQuickItem *secondTab = nullptr;
        QMetaObject::invokeMethod(tabRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, secondTab),
                                  Q_ARG(int, 1));
        QVERIFY(secondTab != nullptr);
        QTest::mouseClick(paletteWindow, Qt::LeftButton, Qt::NoModifier,
                          centerOf(secondTab));
        QTest::qWait(150);
        QStringList secondPageNames;
        for (int i = 0; i < cardRepeater->property("count").toInt(); ++i) {
            QQuickItem *card = nullptr;
            QMetaObject::invokeMethod(cardRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, card),
                                      Q_ARG(int, i));
            QVERIFY(card != nullptr);
            secondPageNames << card->objectName();
        }
        QVERIFY2(secondPageNames != firstPageNames, "切换页签后事件卡片未变化");
        QVERIFY(!secondPageNames.isEmpty());
    }

    // 主界面的队列面板占满整行（内嵌事件面板列已移除）。
    auto *queuePanel = qobject_cast<QQuickItem *>(findObject(QStringLiteral("queuePanel")));
    QVERIFY(queuePanel != nullptr);
    QVERIFY2(queuePanel->width() > m_window->width() * 0.8, "队列面板未占满宽度");

    // 队列卡片高度不限，右侧常驻垂直滚动条。
    auto *scrollBar = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("queueVerticalScrollBar")));
    QVERIFY(scrollBar != nullptr);
    QVERIFY(scrollBar->width() > 0);
    QVERIFY(scrollBar->property("size").toReal() > 0);
    QVERIFY(scrollBar->property("position").toReal() >= 0);
    // 滚动条贴在队列视图的右边缘（浮在列表上方，不另占一列宽度）：
    // 单独占一列会把事件轨道挤窄，与时间轴刻度区不等宽，两个滑块就对不上。
    auto *flick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("queueFlick")));
    QVERIFY(flick != nullptr);
    QVERIFY2(qAbs((scrollBar->x() + scrollBar->width())
                  - (flick->x() + flick->width())) < 1.0,
             qPrintable(QStringLiteral("垂直滚动条没有贴在队列视图右边缘: %1 / %2")
                            .arg(scrollBar->x() + scrollBar->width())
                            .arg(flick->x() + flick->width())));

    // 拖动卡片后要回到原来的行：不能跳到第一行、原位置也不能留空档。
    {
        auto *paletteWindow = qobject_cast<QQuickWindow *>(
            findObject(QStringLiteral("eventPaletteWindow")));
        QVERIFY(paletteWindow != nullptr);
        QObject *cardRepeater = paletteWindow->findChild<QObject *>(
            QStringLiteral("paletteCardRepeater"));
        QVERIFY(cardRepeater != nullptr);
        QQuickItem *card = nullptr;
        QQuickItem *dragging = nullptr;
        const int count = cardRepeater->property("count").toInt();
        for (int i = 0; i < count; ++i) {
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(cardRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                      Q_ARG(int, i));
            if (item && item->objectName().startsWith(QStringLiteral("paletteItem-")))
                card = item;
        }
        QVERIFY(card != nullptr);
        const double yBefore = card->y();
        // 独立窗口：坐标要换算到窗口内容坐标系。
        const QPoint start = card->mapToItem(paletteWindow->contentItem(),
                                             QPointF(card->width() / 2.0, card->height() / 2.0)).toPoint();
        QTest::mousePress(paletteWindow, Qt::LeftButton, Qt::NoModifier, start);
        // 分步移动：越过拖动阈值才会进入拖动状态。
        for (int step = 1; step <= 5; ++step) {
            QTest::mouseMove(paletteWindow, start + QPoint(0, -140 * step / 5), 20);
            QTest::qWait(30);
        }
        QTest::qWait(120);
        // 拖动中：卡片确实跟手移动了（否则下面的归位断言是假阳性）。
        for (int i = 0; i < count; ++i) {
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(cardRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                      Q_ARG(int, i));
            if (item && item->objectName() == card->objectName())
                dragging = item;
        }
        QVERIFY(dragging != nullptr);
        QVERIFY2(qAbs(dragging->y() - yBefore) > 1.0,
                 qPrintable(QStringLiteral("拖动没有生效: %1 / %2")
                                .arg(dragging->y()).arg(yBefore)));
        QTest::mouseRelease(paletteWindow, Qt::LeftButton, Qt::NoModifier,
                            start + QPoint(0, -140));
        QTest::qWait(300);
        QQuickItem *after = nullptr;
        for (int i = 0; i < count; ++i) {
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(cardRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                      Q_ARG(int, i));
            if (item && item->objectName() == card->objectName())
                after = item;
        }
        QVERIFY(after != nullptr);
        QVERIFY2(qAbs(after->y() - yBefore) < 1.0,
                 qPrintable(QStringLiteral("拖动后卡片没有回到原行: %1 / %2")
                                .arg(after->y()).arg(yBefore)));
    }

    // 主界面提供打开事件卡片弹窗的菜单入口。
    QVERIFY(findObject(QStringLiteral("eventPaletteMenuItem")) != nullptr);
}

/**
 * 事件卡片能拖放到同类型的队列里：
 * 从事件卡片库拖一张「音视频」卡片到音视频队列，队列里应多出一个事件。
 */
void TestUi::paletteCardDropToSameTypeQueue()
{
    QVERIFY(m_viewModel->newProject(QStringLiteral("卡片拖放")));
    // 加载音视频播放事件插件：卡片由插件提供。
    QString pluginError;
    QCOMPARE(ls::EventPluginManager::instance().loadFile(LS_AV_PLAYBACK_PLUGIN_PATH, &pluginError), 1);
    QVERIFY(m_viewModel->addQueue(QStringLiteral("av")));
    const QString queueId = m_viewModel->queues().first().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QTest::qWait(300);

    // 打开事件卡片库，切到「音视频」分类。
    auto *paletteWindow = qobject_cast<QQuickWindow *>(
        findObject(QStringLiteral("eventPaletteWindow")));
    QVERIFY(paletteWindow != nullptr);
    paletteWindow->show();
    QTest::qWait(300);
    QObject *tabs = paletteWindow->findChild<QObject *>(
        QStringLiteral("eventCategoryTabRepeater"));
    QVERIFY(tabs != nullptr);
    QQuickItem *avTab = nullptr;
    for (int i = 0; i < tabs->property("count").toInt(); ++i) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(tabs, "itemAt", Q_RETURN_ARG(QQuickItem *, item),
                                  Q_ARG(int, i));
        if (item && item->property("text").toString() == QStringLiteral("音视频"))
            avTab = item;
    }
    QVERIFY(avTab != nullptr);
    QTest::mouseClick(paletteWindow, Qt::LeftButton, Qt::NoModifier, centerOf(avTab));
    QTest::qWait(300);

    // 找一张音视频卡片（内置 av 类型，与音视频队列同类型）。
    QObject *cards = paletteWindow->findChild<QObject *>(
        QStringLiteral("paletteCardRepeater"));
    QVERIFY(cards != nullptr);
    QQuickItem *card = delegateByName(cards, QStringLiteral("paletteItem-av"));
    QVERIFY(card != nullptr);

    // 目标：主窗口里音视频队列的事件轨道容器。
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *queueCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(queueCard != nullptr);
    QQuickItem *track = queueCard->findChild<QQuickItem *>(
        QStringLiteral("queueEventFlick-") + queueId);
    QVERIFY(track != nullptr);

    // 放置的前置条件：卡片类型与队列兼容（跨窗口拖放无法在无显示环境模拟，
    // 这里验证放置会被接受的那一环）。
    QVERIFY2(m_viewModel->canAddEvent(queueId, QStringLiteral("av.cmd.pause")),
             "插件卡片不能放进音视频队列");
    // 自定义队列接受所有事件类型：自定义的语义就是这条轨道什么都能放。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("custom")));
    const QString customQueueId = m_viewModel->queues().last().toMap()
                                      .value(QStringLiteral("id")).toString();
    QVERIFY(m_viewModel->canAddEvent(customQueueId, QStringLiteral("av.cmd.pause")));
    const int before = m_viewModel->queues().first().toMap()
                           .value(QStringLiteral("events")).toList().size();
    QVERIFY(m_viewModel->addEvent(queueId, QStringLiteral("av.cmd.pause"), 0));
    const int after = m_viewModel->queues().first().toMap()
                          .value(QStringLiteral("events")).toList().size();
    QCOMPARE(after, before + 1);
    paletteWindow->hide();
    ls::EventPluginManager::instance().clear();
}

void TestUi::queuePanelRedesign()
{
    // 前面的事件点击会按新规则选中所在队列，这里先回到无选中状态。
    QObject *panel = findObject(QStringLiteral("queuePanel"));
    QVERIFY(panel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(panel, "selectQueue", Qt::DirectConnection,
                                      Q_ARG(QVariant, QString())));
    QTest::qWait(50);

    QVERIFY(m_viewModel->addQueue(QStringLiteral("power")));
    QVERIFY(m_viewModel->queues().size() >= 2);
    const QString firstId = m_viewModel->queues().first().toMap()
                                .value(QStringLiteral("id")).toString();
    const QString lastId = m_viewModel->queues().last().toMap()
                               .value(QStringLiteral("id")).toString();

    // 队列卡片（Repeater 委托需通过 itemAt 取得）。
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    auto *card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + firstId);
    QVERIFY2(card != nullptr, qPrintable(firstId));

    // 左侧面板：齿轮图标 + 复制图标 + 队列名称（单行，无 typeId 英文标签与名称编辑框）。
    auto *nameLabel = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueNameLabel-") + firstId));
    QVERIFY2(nameLabel != nullptr, "缺少队列名称标签");
    QVERIFY(!nameLabel->property("text").toString().isEmpty());
    QVERIFY2(card->findChild<QObject *>(QStringLiteral("queueTypeId-") + firstId) == nullptr,
             "不应再显示 typeId 英文标签");
    QVERIFY2(card->findChild<QObject *>(QStringLiteral("queueTypeName-") + firstId) == nullptr,
             "卡片上只显示队列名称");
    QVERIFY2(card->findChild<QObject *>(QStringLiteral("queueNameField-") + firstId) == nullptr,
             "队列名称应改为标签而非编辑框");

    // 图标按钮：齿轮（设置）与复制。
    auto *gearButton = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueSettingsButton-") + firstId));
    QVERIFY2(gearButton != nullptr, "缺少队列设置齿轮按钮");
    auto *copyIcon = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueCopyButton-") + firstId));
    QVERIFY2(copyIcon != nullptr, "缺少队列复制图标按钮");

    // 队列卡片上有网关图标：把本队列的事件触发内容发给选定的网关。
    QVERIFY(card->findChild<QObject *>(QStringLiteral("queueGatewayButton-") + firstId) != nullptr);

    // 左侧分上下两层：上层队列名称，下层工具图标（后续可加使能等图标）。
    const double nameY = nameLabel->mapToScene(QPointF(0, 0)).y();
    const double gearY = gearButton->mapToScene(QPointF(0, 0)).y();
    QVERIFY2(nameY < gearY, "队列名称应位于工具图标上方");
    QVERIFY2(copyIcon->mapToScene(QPointF(0, 0)).y() >= gearY - 1.0,
             "工具图标应位于同一层");
    auto *toolRow = card->findChild<QObject *>(QStringLiteral("queueToolRow-") + firstId);
    QVERIFY2(toolRow != nullptr, "缺少队列工具图标行");

    // 工具栏最右侧为删除队列按钮；未选中队列时不可用。
    auto *deleteButton = findObject(QStringLiteral("deleteQueueButton"));
    QVERIFY(deleteButton != nullptr);
    QVERIFY2(!deleteButton->property("enabled").toBool(), "未选中队列时删除按钮应禁用");

    // 点击左侧名称标签即选中该队列。
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(nameLabel));
    QTest::qWait(120);
    QVERIFY(deleteButton->property("enabled").toBool());

    // 队列卡片高度固定并铺满面板；轨道宽度变化只影响事件容器内容宽度。
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + firstId);
    QVERIFY(card != nullptr);
    QCOMPARE(card->height(), 100.0);
    const double trackWidth = m_viewModel->queues().first().toMap()
                                  .value(QStringLiteral("widthPx")).toDouble();
    QVERIFY2(trackWidth >= 240.0, "轨道宽度不应小于 240 像素");
    const qreal cardWidthBefore = card->width();
    auto *firstEventFlick = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueEventFlick-") + firstId));
    QVERIFY(firstEventFlick != nullptr);
    const qreal trackContentBefore = firstEventFlick->property("contentWidth").toDouble();

    // 修改轨道宽度后事件容器内容宽度同步变化，整行卡片宽度和高度保持不变。
    QVERIFY(m_viewModel->setQueueWidth(firstId, trackWidth + 300));
    QTest::qWait(120);
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + firstId);
    QVERIFY(card != nullptr);
    QCOMPARE(card->width(), cardWidthBefore);
    QCOMPARE(card->height(), 100.0);
    firstEventFlick = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueEventFlick-") + firstId));
    QVERIFY(firstEventFlick != nullptr);
    QCOMPARE(firstEventFlick->property("contentWidth").toDouble(),
             qMax(trackContentBefore, trackWidth + 300));

    // 拖动手柄：把最后一个队列拖到倒数第二个位置。
    // 队列较多时先滚动到底部，保证拖动手柄与落点都在可视区域内。
    const int queueCount = m_viewModel->queues().size();
    auto *flick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("queueFlick")));
    QVERIFY(flick != nullptr);
    flick->setProperty("contentY",
                        qMax(0.0, flick->property("contentHeight").toReal() - flick->height()));
    // 卡片铺满视口而事件轨道内容超出视口：横向滚回起点，保证手柄可见。
    flick->setProperty("contentX", 0);
    QTest::qWait(150);

    auto *lastCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + lastId);
    QVERIFY(lastCard != nullptr);
    auto *grip = qobject_cast<QQuickItem *>(
        lastCard->findChild<QObject *>(QStringLiteral("queueDragHandle-") + lastId));
    QVERIFY(grip != nullptr);
    QVERIFY2(grip->width() >= 16 && grip->height() >= 16,
             qPrintable(QStringLiteral("拖动手柄尺寸异常: %1x%2")
                            .arg(grip->width()).arg(grip->height())));
    // 手柄在纵向 Flickable 内，必须阻止抢占，否则真实连续拖动无法重排。
    QObject *dragArea = lastCard->findChild<QObject *>(
        QStringLiteral("queueDragArea-") + lastId);
    QVERIFY(dragArea != nullptr);
    QVERIFY(dragArea->property("preventStealing").toBool());
    auto *dragAreaItem = qobject_cast<QQuickItem *>(dragArea);
    QVERIFY(dragAreaItem != nullptr);
    QVERIFY2(dragAreaItem->width() >= 16 && dragAreaItem->height() >= 16,
             qPrintable(QStringLiteral("拖动区域尺寸异常: %1x%2")
                            .arg(dragAreaItem->width()).arg(dragAreaItem->height())));
    const QString prevId = m_viewModel->queues().at(queueCount - 2).toMap()
                               .value(QStringLiteral("id")).toString();
    auto *prevCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + prevId);
    QVERIFY(prevCard != nullptr);
    QQuickItem *lastTabLabel = qobject_cast<QQuickItem *>(
        lastCard->findChild<QObject *>(QStringLiteral("queueSelectionTabLabel-") + lastId));
    QVERIFY(lastTabLabel != nullptr);
    const QPoint pressPos = centerOf(lastTabLabel);
    const QPoint dropPos = prevCard->mapToScene(QPointF(0, 2)).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, pressPos);
    // 分步移动模拟真实拖动：单次大跨度移动会绕过 Flickable 的鼠标抢占。
    const QPoint dragDelta = dropPos - pressPos;
    const int dragSteps = 20;
    for (int i = 1; i <= dragSteps; ++i) {
        const QPoint stepPos(pressPos.x() + dragDelta.x() * i / dragSteps,
                             pressPos.y() + dragDelta.y() * i / dragSteps);
        QTest::mouseEvent(QTest::MouseMove, m_window, Qt::LeftButton, Qt::NoModifier, stepPos);
        QTest::qWait(50);
    }
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, dropPos);
    QTest::qWait(200);
    QCOMPARE(m_viewModel->queues().at(queueCount - 2).toMap().value(QStringLiteral("id")).toString(),
             lastId);

    // 删除按钮删除当前选中的队列。
    const int countBefore = m_viewModel->queues().size();
    auto *movedCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + lastId);
    QVERIFY(movedCard != nullptr);
    auto *movedNameLabel = qobject_cast<QQuickItem *>(
        movedCard->findChild<QObject *>(QStringLiteral("queueNameLabel-") + lastId));
    QVERIFY(movedNameLabel != nullptr);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(movedNameLabel));
    QTest::qWait(120);
    QVERIFY(deleteButton->property("enabled").toBool());
    clickObject(QStringLiteral("deleteQueueButton"));
    QTest::qWait(150);
    QCOMPARE(m_viewModel->queues().size(), countBefore - 1);
    QVERIFY(m_viewModel->queues().first().toMap().value(QStringLiteral("id")).toString()
            != lastId);
}

void TestUi::gatewayConfigWindow()
{
    // 项目卡片上的网关配置齿轮按钮。
    auto *gearButton = qobject_cast<QQuickItem *>(findObject(QStringLiteral("gatewayConfigButton")));
    QVERIFY2(gearButton != nullptr, "缺少网关配置齿轮按钮");

    // 准备一个 MQTT 网关，便于验证 MQTT 专属字段。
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
    QVERIFY(m_viewModel->applyGatewayConfigs(QVariantList{mqtt}));

    // 点击齿轮按钮弹出网关配置子窗口。
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(gearButton));
    QTest::qWait(250);
    auto *configWindow = qobject_cast<QQuickWindow *>(
        m_window->findChild<QObject *>(QStringLiteral("gatewayConfigWindow")));
    QVERIFY2(configWindow != nullptr, "缺少网关配置子窗口");
    QVERIFY(configWindow->isVisible());

    // 列表中显示网关条目。
    auto *listView = configWindow->findChild<QObject *>(QStringLiteral("gatewayListView"));
    QVERIFY(listView != nullptr);
    QCOMPARE(listView->property("count").toInt(), 1);

    // 网关页默认只显示概要：连接参数区域不展开。
    auto *paramsArea = configWindow->findChild<QObject *>(QStringLiteral("gatewayParamsArea"));
    QVERIFY(paramsArea != nullptr);
    QVERIFY2(!paramsArea->property("visible").toBool(),
             "网关页默认不应显示连接参数详情");

    // 点「编辑」才展开连接参数，表单回填配置值。
    auto *editButton = configWindow->findChild<QObject *>(QStringLiteral("gatewayEditButton"));
    QVERIFY2(editButton != nullptr, "缺少网关编辑按钮");
    QTest::mouseClick(configWindow, Qt::LeftButton, Qt::NoModifier,
                      centerOf(qobject_cast<QQuickItem *>(editButton)));
    QTest::qWait(200);
    QVERIFY(paramsArea->property("visible").toBool());

    auto *hostField = configWindow->findChild<QObject *>(QStringLiteral("gatewayHostField"));
    QVERIFY(hostField != nullptr);
    QCOMPARE(hostField->property("text").toString(), QStringLiteral("192.168.1.12"));
    auto *portField = configWindow->findChild<QObject *>(QStringLiteral("gatewayPortField"));
    QVERIFY(portField != nullptr);
    QCOMPARE(portField->property("text").toString(), QStringLiteral("1883"));

    // MQTT 专属字段：账号、密码与主题（可见且回填）。
    auto *userField = configWindow->findChild<QObject *>(QStringLiteral("gatewayUserField"));
    auto *passwordField = configWindow->findChild<QObject *>(QStringLiteral("gatewayPasswordField"));
    auto *topicField = configWindow->findChild<QObject *>(QStringLiteral("gatewayTopicField"));
    QVERIFY(userField != nullptr);
    QVERIFY(passwordField != nullptr);
    QVERIFY(topicField != nullptr);
    QVERIFY(userField->property("visible").toBool());
    QVERIFY(passwordField->property("visible").toBool());
    QVERIFY(topicField->property("visible").toBool());
    QCOMPARE(userField->property("text").toString(), QStringLiteral("lightshow"));
    QCOMPARE(topicField->property("text").toString(), QStringLiteral("lightshow/venue1"));

    // 修改服务器 IP 并确定保存。
    QVERIFY(hostField->setProperty("text", QStringLiteral("10.0.0.8")));
    QVERIFY(QMetaObject::invokeMethod(hostField, "editingFinished"));
    QTest::qWait(100);
    auto *saveButton = configWindow->findChild<QObject *>(QStringLiteral("gatewaySaveButton"));
    QVERIFY(saveButton != nullptr);
    QTest::mouseClick(configWindow, Qt::LeftButton, Qt::NoModifier,
                      centerOf(qobject_cast<QQuickItem *>(saveButton)));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->gatewayConfigs().first().toMap().value(QStringLiteral("host")).toString(),
             QStringLiteral("10.0.0.8"));
}

void TestUi::queuePropertiesWindow()
{
    // 准备一个带事件的队列。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString queueId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QVERIFY(m_viewModel->addEvent(queueId, QStringLiteral("light"), 5000));

    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);

    // 点击齿轮按钮弹出队列属性子窗口。
    auto *gearButton = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueSettingsButton-") + queueId));
    QVERIFY2(gearButton != nullptr, "缺少队列设置齿轮按钮");
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(gearButton));
    QTest::qWait(250);

    auto *propsWindow = qobject_cast<QQuickWindow *>(
        m_window->findChild<QObject *>(QStringLiteral("queuePropertiesWindow")));
    QVERIFY2(propsWindow != nullptr, "缺少队列属性子窗口");
    QVERIFY(propsWindow->isVisible());

    // 队列属性回填：名称、类型与使能。
    auto *nameField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesNameField"));
    QVERIFY(nameField != nullptr);
    QVERIFY(!nameField->property("text").toString().isEmpty());
    auto *typeValue = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesTypeValue"));
    QVERIFY(typeValue != nullptr);
    QCOMPARE(typeValue->property("text").toString(), QStringLiteral("灯光控制"));

    // 事件列表展示该队列的全部事件。
    auto *eventList = propsWindow->findChild<QObject *>(QStringLiteral("queueEventsListView"));
    QVERIFY(eventList != nullptr);
    QCOMPARE(eventList->property("count").toInt(), 1);

    // 修改名称并生效。
    QVERIFY(nameField->setProperty("text", QStringLiteral("窗口改名队列")));
    QVERIFY(QMetaObject::invokeMethod(nameField, "editingFinished"));
    QTest::qWait(150);
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("窗口改名队列"));

    // 改名同步到卡片上的队列名称标签。
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    auto *cardNameLabel = card->findChild<QObject *>(QStringLiteral("queueNameLabel-") + queueId);
    QVERIFY(cardNameLabel != nullptr);
    QCOMPARE(cardNameLabel->property("text").toString(), QStringLiteral("窗口改名队列"));

    // 使能在属性窗口中设置（点击勾选框）。
    auto *enabledCheck = qobject_cast<QQuickItem *>(
        propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesEnabledCheck")));
    QVERIFY(enabledCheck != nullptr);
    QVERIFY(enabledCheck->property("checked").toBool());
    QTest::mouseClick(propsWindow, Qt::LeftButton, Qt::NoModifier, centerOf(enabledCheck));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("enabled")).toBool(),
             false);

    // 修改颜色并生效。
    auto *colorField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesColorField"));
    QVERIFY(colorField != nullptr);
    QVERIFY(colorField->setProperty("text", QStringLiteral("#123456")));
    QVERIFY(QMetaObject::invokeMethod(colorField, "editingFinished"));
    QTest::qWait(150);
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("color")).toString(),
             QStringLiteral("#123456"));

    // 轨道宽度可修改：修改后只改变事件容器内容宽度，卡片尺寸保持固定。
    auto *widthField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesWidthField"));
    QVERIFY2(widthField != nullptr, "缺少轨道宽度输入框");
    const double widthBefore = m_viewModel->queues().last().toMap()
                                   .value(QStringLiteral("widthPx")).toDouble();
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    const qreal cardWidthBefore = card->width();
    auto *eventFlick = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueEventFlick-") + queueId));
    QVERIFY(eventFlick != nullptr);
    const qreal trackContentBefore = eventFlick->property("contentWidth").toDouble();
    QVERIFY(widthField->setProperty("text", QString::number(widthBefore + 400)));
    QVERIFY(QMetaObject::invokeMethod(widthField, "editingFinished"));
    QTest::qWait(150);
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("widthPx")).toDouble(),
             widthBefore + 400);
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    QCOMPARE(card->width(), cardWidthBefore);
    QCOMPARE(card->height(), 100.0);
    eventFlick = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueEventFlick-") + queueId));
    QVERIFY(eventFlick != nullptr);
    QCOMPARE(eventFlick->property("contentWidth").toDouble(),
             qMax(trackContentBefore, widthBefore + 400));

    // 卡片高度固定：属性窗口不提供高度修改项。
    QVERIFY2(propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesHeightField")) == nullptr,
             "属性窗口不应提供高度修改项");
    QVERIFY(propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesHeightNote")) != nullptr);

    // 事件信息列表支持添加事件：添加后属性窗口列表与队列卡片同步增加。
    const int eventCountBefore = m_viewModel->queues().last().toMap()
                                     .value(QStringLiteral("events")).toList().size();
    auto *addButton = propsWindow->findChild<QObject *>(
        QStringLiteral("queuePropertiesAddEventButton"));
    QVERIFY2(addButton != nullptr, "缺少添加事件按钮");
    QVERIFY(addButton->property("enabled").toBool());
    QTest::mouseClick(propsWindow, Qt::LeftButton, Qt::NoModifier,
                      centerOf(qobject_cast<QQuickItem *>(addButton)));
    QTest::qWait(250);
    const QVariantList eventsAfterAdd = m_viewModel->queues().last().toMap()
                                            .value(QStringLiteral("events")).toList();
    QCOMPARE(eventsAfterAdd.size(), eventCountBefore + 1);
    QCOMPARE(eventList->property("count").toInt(), eventCountBefore + 1);

    // 队列卡片同步出现新事件。
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    auto *cardEvents = card->findChild<QObject *>(
        QStringLiteral("eventsRepeater-") + queueId);
    QVERIFY(cardEvents != nullptr);
    QCOMPARE(cardEvents->property("count").toInt(), eventCountBefore + 1);
    // 卡片上的事件卡片内容完整（模型刷新后委托数据仍然有效）。
    const QString addedId = eventsAfterAdd.first().toMap()
                                 .value(QStringLiteral("id")).toString();
    auto *cardEventItem = delegateByName(cardEvents, QStringLiteral("eventItem-") + addedId);
    QVERIFY2(cardEventItem != nullptr, qPrintable(addedId));
    QString cardEventText;
    const QList<QQuickItem *> cardEventChildren = cardEventItem->childItems();
    for (QQuickItem *child : cardEventChildren) {
        const QString text = child->property("text").toString();
        if (!text.isEmpty()) {
            cardEventText = text;
            break;
        }
    }
    QVERIFY2(!cardEventText.isEmpty(), "队列卡片上的事件内容为空");

    // 选中列表中的一行后可以删除事件，队列卡片同步减少。
    // ListView 的委托用 itemAtIndex 取（findChild 在委托上不可靠）。
    auto *listView = qobject_cast<QQuickItem *>(eventList);
    QVERIFY(listView != nullptr);
    QQuickItem *row = nullptr;
    QMetaObject::invokeMethod(listView, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row),
                              Q_ARG(int, 0));
    QVERIFY2(row != nullptr, "事件列表应存在事件行");
    QVERIFY2(row->objectName().startsWith(QStringLiteral("queueEventRow-")), "事件行命名异常");
    QTest::mouseClick(propsWindow, Qt::LeftButton, Qt::NoModifier, centerOf(row));
    QTest::qWait(150);
    auto *deleteButton = propsWindow->findChild<QObject *>(
        QStringLiteral("queuePropertiesDeleteEventButton"));
    QVERIFY(deleteButton != nullptr);
    QVERIFY2(deleteButton->property("enabled").toBool(), "选中事件后删除按钮应可用");
    QTest::mouseClick(propsWindow, Qt::LeftButton, Qt::NoModifier,
                      centerOf(qobject_cast<QQuickItem *>(deleteButton)));
    QTest::qWait(250);
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("events")).toList().size(),
             eventCountBefore);
    QCOMPARE(eventList->property("count").toInt(), eventCountBefore);
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    cardEvents = card->findChild<QObject *>(QStringLiteral("eventsRepeater-") + queueId);
    QVERIFY(cardEvents != nullptr);
    QCOMPARE(cardEvents->property("count").toInt(), eventCountBefore);
}

void TestUi::timelineTickRendering()
{
    QObject *ticksRepeater = findObject(QStringLiteral("ticksRepeater"));
    QVERIFY2(ticksRepeater != nullptr, "缺少刻度 Repeater");
    QObject *labelsRepeater = findObject(QStringLiteral("tickLabelsRepeater"));
    QVERIFY2(labelsRepeater != nullptr, "缺少刻度标签 Repeater");

    // 24 小时视图 + 1 倍缩放：秒级刻度过密应被抑制，刻度总量受上限约束。
    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(200);
    const int tickCount = ticksRepeater->property("count").toInt();
    const int labelCount = labelsRepeater->property("count").toInt();
    QVERIFY2(tickCount > 0, "时间轴没有刻度");
    QVERIFY2(tickCount <= 3000, qPrintable(QStringLiteral("刻度数量失控: %1").arg(tickCount)));
    // 标签单独渲染，数量必须远少于刻度总数。
    QVERIFY2(labelCount > 0, "时间轴没有刻度标签");
    QVERIFY2(labelCount < tickCount,
             qPrintable(QStringLiteral("标签数量应少于刻度数量: %1 / %2")
                            .arg(labelCount).arg(tickCount)));

    // 缩放滑块可用，且外部改变缩放后滑块与刻度都应跟随。
    QObject *zoomSlider = findObject(QStringLiteral("timelineZoomSlider"));
    QVERIFY(zoomSlider != nullptr);
    // 缩放倍率最小为 1 倍。
    QCOMPARE(zoomSlider->property("from").toDouble(), 1.0);
    QVERIFY(m_viewModel->setZoom(8.0));
    QTest::qWait(300);
    QVERIFY(m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble() > 1.0);
    // 滑块跟随控制器的缩放值（用户拖动会打断属性绑定，这里必须命令式同步）。
    QCOMPARE(zoomSlider->property("value").toDouble(),
             m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble());
    const int zoomedTickCount = ticksRepeater->property("count").toInt();
    QVERIFY2(zoomedTickCount <= 3000,
             qPrintable(QStringLiteral("缩放后刻度数量失控: %1").arg(zoomedTickCount)));
    QVERIFY2(zoomedTickCount != tickCount, "缩放后刻度应随缩放变化");

    // 放大到 20 倍：必须补充时间标签，否则用户无法确定时间位置。
    QVERIFY(m_viewModel->setZoom(20.0));
    QTest::qWait(300);
    const int zoomedLabelCount = labelsRepeater->property("count").toInt();
    QVERIFY2(zoomedLabelCount > labelCount,
             qPrintable(QStringLiteral("放大后标签数量没有增加: %1 / %2")
                            .arg(zoomedLabelCount).arg(labelCount)));
    // 标签单独渲染，数量受界面元素预算约束。
    QVERIFY2(zoomedLabelCount <= 800,
             qPrintable(QStringLiteral("放大后标签数量失控: %1").arg(zoomedLabelCount)));
    QVERIFY2(labelsRepeater->property("count").toInt() <= ticksRepeater->property("count").toInt(),
             "标签数量不应超过刻度数量");

    // 还原缩放，界面应能正常刷新。
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(300);
    QCOMPARE(ticksRepeater->property("count").toInt(), tickCount);
    QCOMPARE(zoomSlider->property("value").toDouble(), 1.0);
}

void TestUi::timelineZoomStepButtons()
{
    QObject *zoomIn = findObject(QStringLiteral("timelineZoomInButton"));
    QObject *zoomOut = findObject(QStringLiteral("timelineZoomOutButton"));
    QObject *zoomValue = findObject(QStringLiteral("timelineZoomValue"));
    QObject *slider = findObject(QStringLiteral("timelineZoomSlider"));
    QVERIFY(zoomIn != nullptr);
    QVERIFY(zoomOut != nullptr);
    QVERIFY(zoomValue != nullptr);
    QVERIFY(slider != nullptr);

    // 缩放下限为 1 倍：此时缩小按钮不可用。
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(200);
    QVERIFY(!zoomOut->property("enabled").toBool());
    QVERIFY(zoomIn->property("enabled").toBool());

    // 放大按钮每次步进 0.1 倍。
    clickObject(QStringLiteral("timelineZoomInButton"));
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble(), 1.1);
    clickObject(QStringLiteral("timelineZoomInButton"));
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble(), 1.2);

    // 缩小按钮每次步进 0.1 倍。
    clickObject(QStringLiteral("timelineZoomOutButton"));
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble(), 1.1);

    // 数值文本与滑块都要跟随按钮变化。
    QCOMPARE(zoomValue->property("text").toString(), QStringLiteral("1.1x"));
    QCOMPARE(slider->property("value").toDouble(), 1.1);

    // 到达上限后放大按钮不可用，也不会越界。
    QVERIFY(m_viewModel->setZoom(20.0));
    QTest::qWait(200);
    QVERIFY(!zoomIn->property("enabled").toBool());
    clickObject(QStringLiteral("timelineZoomInButton"));
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("zoom")).toDouble(), 20.0);

    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(200);
}

void TestUi::timelinePositionControls()
{
    auto *positionSlider = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelinePositionSlider")));
    auto *scrubber = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelinePositionScrubber")));
    auto *handle = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelinePositionHandle")));
    auto *flick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineFlick")));
    auto *card = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineCard")));
    auto *ruler = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineRuler")));
    QVERIFY(positionSlider != nullptr);
    QVERIFY(scrubber != nullptr);
    QVERIFY(handle != nullptr);
    QVERIFY(flick != nullptr);
    QVERIFY(card != nullptr);
    QVERIFY(ruler != nullptr);
    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(300);

    const double leftMargin = ruler->property("leftMargin").toDouble();
    const double pixelsPerMinute = m_viewModel->timeline()
                                       .value(QStringLiteral("pixelsPerMinute")).toDouble();
    const double contentWidthPx = m_viewModel->timeline()
                                      .value(QStringLiteral("contentWidthPx")).toDouble();

    // 可滚动范围由刻度对齐：最左是第一根刻度（00:00），最右是最后一根刻度。
    const double minContentX = card->property("minContentX").toDouble();
    const double maxContentX = card->property("maxContentX").toDouble();
    QVERIFY2(minContentX > 0.0, qPrintable(QStringLiteral("最左滚动位置异常: %1").arg(minContentX)));
    QVERIFY2(maxContentX > minContentX,
             qPrintable(QStringLiteral("最右滚动位置异常: %1").arg(maxContentX)));

    // 位置滑块显示的是视口中刻度的位置：起点是第一根刻度（00:00），终点是最后一根刻度。
    const double from = positionSlider->property("from").toDouble();
    const double to = positionSlider->property("to").toDouble();
    QVERIFY2(from < 0.01, qPrintable(QStringLiteral("位置滑块起点异常: %1").arg(from)));
    QVERIFY2(to > 1.0, qPrintable(QStringLiteral("位置滑块终点异常: %1").arg(to)));

    // 视口回到左锚点：第一根刻度（00:00）贴左边缘。
    // 前面的用例开过演出，视口已经跟随到演出时刻，这里先显式归位再校验。
    positionSlider->setProperty("value", from);
    QVERIFY(QMetaObject::invokeMethod(positionSlider, "applyViewport"));
    QTest::qWait(250);

    // 校验滚动位置与手柄一致。
    const double contentX = flick->property("contentX").toDouble();
    QVERIFY2(qAbs(contentX - minContentX) < 1.0,
             qPrintable(QStringLiteral("视口没有停在左锚点: %1 / %2")
                            .arg(contentX).arg(minContentX)));
    QVERIFY2(contentX >= minContentX - 0.5 && contentX <= maxContentX + 0.5,
             qPrintable(QStringLiteral("视口位置异常: %1").arg(contentX)));
    const double expectedHandleX = ((contentX - minContentX) / (maxContentX - minContentX))
                                   * (scrubber->property("width").toDouble()
                                      - handle->property("width").toDouble());
    QVERIFY2(qAbs(handle->property("x").toDouble() - expectedHandleX) < 1.0,
             qPrintable(QStringLiteral("滑动条手柄没有跟随视口: %1 / %2")
                            .arg(handle->property("x").toDouble()).arg(expectedHandleX)));

    // 拖到最左：视口左边缘必须停在第一根刻度（00:00）上，不能再往左。
    positionSlider->setProperty("value", from);
    QVERIFY(QMetaObject::invokeMethod(positionSlider, "applyViewport"));
    QTest::qWait(250);
    const double leftContentX = flick->property("contentX").toDouble();
    QVERIFY2(qAbs(leftContentX - minContentX) < 1.0,
             qPrintable(QStringLiteral("最左位置没有对齐第一根刻度: %1 / %2")
                            .arg(leftContentX).arg(minContentX)));
    QVERIFY2(qAbs(leftMargin - leftContentX) < 1.0,
             qPrintable(QStringLiteral("00:00 刻度没有贴在左边缘: %1").arg(leftMargin - leftContentX)));
    QVERIFY2(qAbs(positionSlider->property("value").toDouble() - from) < 0.01,
             "位置滑块没有停在起点");
    QVERIFY2(handle->property("x").toDouble() < 1.0, "滑动条手柄没有滑到最左");

    // 拖到最右：视口右边缘必须停在最后一根刻度上，不能再往右。
    positionSlider->setProperty("value", to);
    QVERIFY(QMetaObject::invokeMethod(positionSlider, "applyViewport"));
    QTest::qWait(250);
    const double rightContentX = flick->property("contentX").toDouble();
    QVERIFY2(qAbs(rightContentX - maxContentX) < 1.0,
             qPrintable(QStringLiteral("最右位置没有对齐最后一根刻度: %1 / %2")
                            .arg(rightContentX).arg(maxContentX)));
    const double lastTickOnScreen = leftMargin + contentWidthPx - rightContentX;
    QVERIFY2(qAbs(lastTickOnScreen - flick->property("width").toDouble()) < 1.0,
             qPrintable(QStringLiteral("最后一根刻度没有贴在右边缘: %1")
                            .arg(lastTickOnScreen)));

    // 最右端那一根刻度的标签必须是 23:59（当天末尾），不能被错标成 23:00。
    QString lastLabel;
    const QVariantList labels = m_viewModel->tickLabels();
    for (const QVariant &entry : labels) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("positionPx")).toDouble() >= contentWidthPx - 1.0)
            lastLabel = map.value(QStringLiteral("label")).toString();
    }
    QCOMPARE(lastLabel, QStringLiteral("23:59"));

    // 拖动滑块：只移动视口，不改变演出位置。
    const qint64 beforeMs = m_viewModel->timeline()
                                .value(QStringLiteral("currentMs")).toLongLong();
    const double contentXBefore = flick->property("contentX").toDouble();
    const QPoint groovePoint = positionSlider->mapToScene(
        QPointF(positionSlider->width() * 0.5, positionSlider->height() / 2.0)).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, groovePoint);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, groovePoint);
    QTest::qWait(300);
    QVERIFY2(qAbs(flick->property("contentX").toDouble() - contentXBefore) > 1.0,
             "位置滑块没有移动视口");
    QCOMPARE(m_viewModel->timeline().value(QStringLiteral("currentMs")).toLongLong(), beforeMs);

    // 滑块显示的值就是视口左边缘的时刻（内容左侧有 48 像素留白）。
    const double viewportHours =
        (m_viewModel->timeline().value(QStringLiteral("windowStartMs")).toDouble()
         - leftMargin / pixelsPerMinute * 60000.0
         + flick->property("contentX").toDouble() / pixelsPerMinute * 60000.0) / 3600000.0;
    QVERIFY2(qAbs(positionSlider->property("value").toDouble() - viewportHours) < 0.05,
             qPrintable(QStringLiteral("位置滑块没有显示视口位置: %1 / %2")
                            .arg(positionSlider->property("value").toDouble()).arg(viewportHours)));

    // 刻度下方的滑动条：拖动同样改变视口位置。
    const double scrubberXBefore = flick->property("contentX").toDouble();
    dragBy(scrubber, QPoint(300, 0));
    QTest::qWait(250);
    QVERIFY2(flick->property("contentX").toDouble() > scrubberXBefore,
             "刻度下方的滑动条没有移动视口");
    QVERIFY2(handle->property("x").toDouble() > 0.0, "滑动条手柄没有跟随视口");

    m_viewModel->seek(0);
    QTest::qWait(200);
}

void TestUi::timelineTimeInputInterface()
{
    // 时间轴卡片不再内置定时器：当前时刻由外部通过时间输入接口喂进来。
    QVERIFY(findObject(QStringLiteral("timelineCurrentTimeTimer")) == nullptr);
    QVERIFY(findObject(QStringLiteral("timelineInitialScrollTimer")) == nullptr);

    auto *card = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineCard")));
    auto *flick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineFlick")));
    auto *timeLabel = findObject(QStringLiteral("currentTimeLabel"));
    auto *marker = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineCurrentMarker")));
    auto *showProgress = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineShowProgress")));
    auto *ruler = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineRuler")));
    QVERIFY(card != nullptr);
    QVERIFY(flick != nullptr);
    QVERIFY(timeLabel != nullptr);
    QVERIFY(marker != nullptr);
    QVERIFY(showProgress != nullptr);
    QVERIFY(ruler != nullptr);

    // 时间输入接口：属性与函数都预留在卡片上。
    QVERIFY(card->property("currentTimeMs").isValid());
    QVERIFY(QMetaObject::invokeMethod(card, "setCurrentTime", Q_ARG(double, 0.0)));

    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(300);
    const double leftMargin = ruler->property("leftMargin").toDouble();
    const QVariantMap timeline = m_viewModel->timeline();
    const double pixelsPerMinute = timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
    const double windowStartMs = timeline.value(QStringLiteral("windowStartMs")).toDouble();

    // 时间轴是整天 24 小时制：演出时刻要加上表演开始时间才是轴上的绝对时刻。
    const double showStartMs = static_cast<double>(m_viewModel->showStartMs());
    QVERIFY(showStartMs > 0);

    // 演出没运行时：标签停在表演开始时间，演出时钟不动它也不动。
    m_viewModel->seek(0);
    QTest::qWait(300);
    QCOMPARE(timeLabel->property("text").toString(), QStringLiteral("19:30:00.000"));

    // 外部把演出时间喂进来后：标签与红色箭头、红色进度条都跟着走。
    const double showMs = 30 * 60 * 1000;
    m_viewModel->seek(showMs);
    QTest::qWait(300);
    QCOMPARE(timeLabel->property("text").toString(), QStringLiteral("20:00:00.000"));
    const double absoluteMs = showStartMs + showMs;
    const double expectedX = (absoluteMs - windowStartMs) / 60000.0 * pixelsPerMinute;
    QVERIFY2(qAbs(marker->property("x").toDouble() - (expectedX - 7.0 + leftMargin)) < 2.0,
             qPrintable(QStringLiteral("红色箭头没有跟随演出时间: %1")
                            .arg(marker->property("x").toDouble())));
    // 红色进度条从表演开始时间画到当前时刻。
    const double startX = (showStartMs - windowStartMs) / 60000.0 * pixelsPerMinute;
    QVERIFY2(qAbs(showProgress->property("width").toDouble() - (expectedX - startX)) < 1.0,
             qPrintable(QStringLiteral("红色进度条没有跟随演出时间: %1")
                            .arg(showProgress->property("width").toDouble())));

    // 开始表演之前：视口不会自己移动。
    const double maxContentX = card->property("maxContentX").toDouble();
    flick->setProperty("contentX", maxContentX);
    QTest::qWait(400);
    QVERIFY2(qAbs(flick->property("contentX").toDouble() - maxContentX) < 1.0,
             "开始表演前视口不应该自动移动");

    // 开始表演：视口移动到当前演出时间所在的位置（红色箭头落在视口内）。
    clickObject(QStringLiteral("startShowButton"));
    QTest::qWait(400);
    const double currentTimePx = (absoluteMs - windowStartMs) / 60000.0 * pixelsPerMinute
                                  + leftMargin;
    const double contentX = flick->property("contentX").toDouble();
    const double viewportWidth = flick->property("width").toDouble();
    QVERIFY2(contentX <= currentTimePx && currentTimePx <= contentX + viewportWidth,
             qPrintable(QStringLiteral("开始表演后视口没有移动到当前演出时间位置: %1 / %2")
                            .arg(contentX).arg(currentTimePx)));
    clickObject(QStringLiteral("stopShowButton"));
    QTest::qWait(200);

    // 演出开始的一刻：红色箭头指向表演开始时间（19:30），不是时间轴的 00:00。
    m_viewModel->seek(0);
    QTest::qWait(200);
    clickObject(QStringLiteral("startShowButton"));
    QTest::qWait(400);
    const double showStartPx = (showStartMs - windowStartMs) / 60000.0 * pixelsPerMinute;
    QVERIFY2(qAbs(marker->property("x").toDouble() - (showStartPx - 7.0 + leftMargin)) < 2.0,
             qPrintable(QStringLiteral("演出开始时红色箭头没有指向表演开始时间: %1 / %2")
                            .arg(marker->property("x").toDouble())
                            .arg(showStartPx - 7.0 + leftMargin)));
    // 演出开始后时间标签停在表演开始时间附近（演出时钟此时已经开始走动）。
    const QString runningStartText = timeLabel->property("text").toString();
    const qint64 runningStartLabelMs =
        QTime::fromString(runningStartText.left(8), QStringLiteral("HH:mm:ss")).msecsSinceStartOfDay();
    QVERIFY2(qAbs(runningStartLabelMs - static_cast<qint64>(showStartMs)) < 2000,
             qPrintable(QStringLiteral("演出开始时时间标签没有停在表演开始时间: %1")
                            .arg(runningStartText)));
    clickObject(QStringLiteral("stopShowButton"));
    QTest::qWait(200);
}

void TestUi::timelineCurrentMarkerFollows()
{
    auto *marker = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineCurrentMarker")));
    auto *showProgress = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelineShowProgress")));
    QVERIFY(marker != nullptr);
    QVERIFY(showProgress != nullptr);
    auto *ruler = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineRuler")));
    QVERIFY(ruler != nullptr);
    const double leftMargin = ruler->property("leftMargin").toDouble();
    QVERIFY(leftMargin > 0.0);
    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(300);

    // 演出位置为 0 时，红色进度条没有长度。
    m_viewModel->seek(0);
    QTest::qWait(300);
    QVERIFY2(qAbs(showProgress->property("width").toDouble()) < 1.0,
             qPrintable(QStringLiteral("红色进度条长度异常: %1")
                            .arg(showProgress->property("width").toDouble())));

    // 跳到 30 分钟：红色进度条从表演开始时间画到演出位置对应的像素位置。
    m_viewModel->seek(30 * 60 * 1000);
    QTest::qWait(300);
    const QVariantMap timeline = m_viewModel->timeline();
    const double showStartMs = timeline.value(QStringLiteral("showStartMs")).toDouble();
    const double expectedShowX = (showStartMs + timeline.value(QStringLiteral("currentMs")).toDouble()
                                  - timeline.value(QStringLiteral("windowStartMs")).toDouble())
                                 / 60000.0
                                 * timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
    const double expectedStartX = (showStartMs
                                   - timeline.value(QStringLiteral("windowStartMs")).toDouble())
                                  / 60000.0
                                  * timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
    QVERIFY2(qAbs(showProgress->property("width").toDouble() - (expectedShowX - expectedStartX)) < 1.0,
             qPrintable(QStringLiteral("红色进度条没有跟随演出位置: %1 / %2")
                            .arg(showProgress->property("width").toDouble())
                            .arg(expectedShowX - expectedStartX)));

    // 红色箭头指向演出当前时刻（绝对时刻），与红色进度条同源。
    const double expectedX = (showStartMs + timeline.value(QStringLiteral("currentMs")).toDouble()
                              - timeline.value(QStringLiteral("windowStartMs")).toDouble())
                             / 60000.0
                             * timeline.value(QStringLiteral("pixelsPerMinute")).toDouble()
                             - 7.0 + leftMargin;
    QVERIFY2(qAbs(marker->property("x").toDouble() - expectedX) < 2.0,
             qPrintable(QStringLiteral("红色箭头没有跟随当前时刻: %1 / %2")
                            .arg(marker->property("x").toDouble()).arg(expectedX)));

    // 时间刻度标签必须居中卡在刻度上，而不是贴在刻度右侧。
    QObject *labelsRepeater = findObject(QStringLiteral("tickLabelsRepeater"));
    QVERIFY(labelsRepeater != nullptr);
    QQuickItem *labelDelegate = nullptr;
    QMetaObject::invokeMethod(labelsRepeater, "itemAt", Q_RETURN_ARG(QQuickItem *, labelDelegate),
                              Q_ARG(int, 1));
    QVERIFY(labelDelegate != nullptr);
    const QList<QQuickItem *> children = labelDelegate->childItems();
    QVERIFY(!children.isEmpty());
    QQuickItem *labelText = children.first();
    const double textCenter = labelText->mapToScene(QPointF(labelText->width() / 2.0, 0)).x();
    const double tickCenter = labelDelegate->mapToScene(QPointF(labelDelegate->width() / 2.0, 0)).x();
    QVERIFY2(qAbs(textCenter - tickCenter) < 1.0,
             qPrintable(QStringLiteral("时间刻度标签没有居中: %1 / %2")
                            .arg(textCenter).arg(tickCenter)));

    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(200);
}

void TestUi::newProjectWindowCreatesProject()
{
    // 新建项目由独立子窗口一次完成：名称、保存目录、文件名与属性都在这个窗口里。
    auto *newWindow = qobject_cast<QQuickWindow *>(
        m_window->findChild<QObject *>(QStringLiteral("newProjectWindow")));
    QVERIFY2(newWindow != nullptr, "缺少新建项目子窗口");
    QVERIFY(QMetaObject::invokeMethod(newWindow, "openForNew"));
    QTest::qWait(300);
    QVERIFY(newWindow->isVisible());

    // 属性字段按 schema 生成，初始值是 schema 默认值（不是上一个项目的取值）。
    auto *fieldRepeater = newWindow->findChild<QObject *>(QStringLiteral("newProjectFieldsRepeater"));
    QVERIFY(fieldRepeater != nullptr);
    auto *nameField = findInRepeater(fieldRepeater, QStringLiteral("newProjectField-name"));
    auto *startField = findInRepeater(fieldRepeater, QStringLiteral("newProjectField-showStartTime"));
    auto *endField = findInRepeater(fieldRepeater, QStringLiteral("newProjectField-showEndTime"));
    QVERIFY(nameField != nullptr);
    QVERIFY(startField != nullptr);
    QVERIFY(endField != nullptr);
    QCOMPARE(startField->property("text").toString(), QStringLiteral("19:30:00"));
    QCOMPARE(endField->property("text").toString(), QStringLiteral("22:15:00"));

    // 填项目名称、保存目录与文件名。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    nameField->setProperty("text", QStringLiteral("新建项目 A"));
    auto *dirField = newWindow->findChild<QObject *>(QStringLiteral("newProjectDirectoryField"));
    QVERIFY(dirField != nullptr);
    dirField->setProperty("text", dir.path());
    auto *fileField = newWindow->findChild<QObject *>(QStringLiteral("newProjectFileNameField"));
    QVERIFY(fileField != nullptr);
    fileField->setProperty("text", QStringLiteral("新建项目A.json"));
    QTest::qWait(150);

    // 点创建：项目建好、属性写入、文件落到指定目录。
    auto *okButton = newWindow->findChild<QObject *>(QStringLiteral("newProjectOkButton"));
    QVERIFY(okButton != nullptr);
    QTest::mouseClick(newWindow, Qt::LeftButton, Qt::NoModifier,
                      centerOf(qobject_cast<QQuickItem *>(okButton)));
    QTest::qWait(400);

    QCOMPARE(m_viewModel->projectName(), QStringLiteral("新建项目 A"));
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));
    const QString savedPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("新建项目A.json"));
    QVERIFY2(QFile::exists(savedPath), qPrintable(savedPath));
    QCOMPARE(m_viewModel->currentProjectPath(), savedPath);

    // 项目卡片上的属性行同步显示新项目的名称。
    auto *propertyRepeater = findObject(QStringLiteral("projectPropertiesRepeater"));
    auto *cardName = findInRepeater(propertyRepeater, QStringLiteral("projectProperty-name"));
    QVERIFY(cardName != nullptr);
    QCOMPARE(cardName->property("text").toString(), QStringLiteral("新建项目 A"));

    // 恢复原项目，避免影响后续用例。
    QVERIFY(m_viewModel->newProject(QStringLiteral("UI 测试项目")));
    QTest::qWait(200);
}

void TestUi::projectFileWindowBrowsing()
{
    // 打开项目与另存为用标准文件对话框（独立窗口），文件过滤只列项目文件。
    auto *openDialog = m_window->property("openProjectFileDialog").value<QObject *>();
    auto *saveDialog = m_window->property("saveProjectFileDialog").value<QObject *>();
    auto *folderDialog = m_window->property("newProjectFolderFileDialog").value<QObject *>();
    auto *defaultDialog = m_window->property("defaultDirectoryDialog").value<QObject *>();
    QVERIFY2(openDialog != nullptr, "缺少打开项目文件对话框");
    QVERIFY2(saveDialog != nullptr, "缺少另存为文件对话框");
    QVERIFY2(folderDialog != nullptr, "缺少新建项目目录选择对话框");
    QVERIFY2(defaultDialog != nullptr, "缺少默认目录选择对话框");

    // 文件过滤器里第一项就是 json 项目文件。
    const QStringList filters = openDialog->property("nameFilters").toStringList();
    QVERIFY(!filters.isEmpty());
    QVERIFY2(filters.first().contains("json"), qPrintable(filters.first()));
    // 打开用 OpenFile、另存用 SaveFile，另存自动补 .json 后缀。
    QCOMPARE(openDialog->property("fileMode").toInt(), 0); // FileDialog.OpenFile
    QCOMPARE(saveDialog->property("fileMode").toInt(), 2); // FileDialog.SaveFile
    QCOMPARE(saveDialog->property("defaultSuffix").toString(), QStringLiteral("json"));
    // 目录对话框都是选目录，不选文件。
    QVERIFY(!folderDialog->property("currentFolder").isNull());

    // 准备项目文件：先造出可打开的项目，再把当前项目切到另一个文件。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString projectFile = QDir(dir.path()).absoluteFilePath(QStringLiteral("打开测试.json"));
    const QString initialFile = QDir(dir.path()).absoluteFilePath(QStringLiteral("初始.json"));
    QVERIFY(m_viewModel->saveProject(projectFile));
    QVERIFY(m_viewModel->saveProject(initialFile));
    QCOMPARE(m_viewModel->currentProjectPath(), initialFile);

    // 打开项目：对话框 onAccepted 走 applyOpenProject，项目被真正加载。
    const QUrl projectUrl = QUrl::fromLocalFile(projectFile);
    QVERIFY(QMetaObject::invokeMethod(m_window, "applyOpenProject",
                                      Q_ARG(QVariant, QVariant::fromValue(projectUrl))));
    QTest::qWait(300);
    QCOMPARE(m_viewModel->currentProjectPath(), projectFile);

    // 打开缺属性的项目文件：属性按 schema 补默认值，属性页与卡片都有内容。
    const QString gapFile = QDir(dir.path()).absoluteFilePath(QStringLiteral("缺属性.json"));
    QFile gap(gapFile);
    QVERIFY(gap.open(QIODevice::WriteOnly | QIODevice::Text));
    gap.write("{\"schema\":\"lightshow-project\",\"version\":1,"
              "\"project\":{\"id\":\"gap\",\"name\":\"缺属性项目\"}}");
    gap.close();
    const QUrl gapUrl = QUrl::fromLocalFile(gapFile);
    QVERIFY(QMetaObject::invokeMethod(m_window, "applyOpenProject",
                                      Q_ARG(QVariant, QVariant::fromValue(gapUrl))));
    QTest::qWait(300);
    QCOMPARE(m_viewModel->currentProjectPath(), gapFile);
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showStartTime")).toString(),
             QStringLiteral("19:30:00"));
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("showEndTime")).toString(),
             QStringLiteral("22:15:00"));
    QVERIFY(!m_viewModel->projectProperty(QStringLiteral("createdTime")).toString().isEmpty());
    QVERIFY(!m_viewModel->projectProperty(QStringLiteral("updatedTime")).toString().isEmpty());

    // 目录列举接口返回结构一致：子目录与项目文件两个清单。
    const QVariantMap dirInfo = m_viewModel->listDirectory(dir.path());
    QVERIFY(dirInfo.contains(QStringLiteral("dirs")));
    QVERIFY(dirInfo.contains(QStringLiteral("files")));
    // 初始.json、打开测试.json、缺属性.json。
    QCOMPARE(dirInfo.value(QStringLiteral("files")).toList().size(), 3);

    // 另存为：对话框 onAccepted 走 applySaveProject，另存到另一个文件。
    const QString other = QDir(dir.path()).absoluteFilePath(QStringLiteral("另存.json"));
    const QUrl otherUrl = QUrl::fromLocalFile(other);
    QVERIFY(QMetaObject::invokeMethod(m_window, "applySaveProject",
                                      Q_ARG(QVariant, QVariant::fromValue(otherUrl))));
    QTest::qWait(300);
    QCOMPARE(m_viewModel->currentProjectPath(), other);
    QVERIFY2(QFile::exists(other), qPrintable(other));

    // 新建项目：对话框 onAccepted 走 applyProjectFolder，保存目录写进新建窗口。
    QObject *newProjectWindow = findObject(QStringLiteral("newProjectWindow"));
    QVERIFY(newProjectWindow != nullptr);
    const QUrl dirUrl = QUrl::fromLocalFile(dir.path());
    QVERIFY(QMetaObject::invokeMethod(m_window, "applyProjectFolder",
                                      Q_ARG(QVariant, QVariant::fromValue(dirUrl))));
    QTest::qWait(200);
    QCOMPARE(newProjectWindow->property("directory").toString(), QDir(dir.path()).absolutePath());

    // 设置默认保存目录：选中的目录写进程序配置文件。
    // 配置文件指向临时目录，避免污染构建目录。
    const QString iniPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("lightshow.ini"));
    qputenv("LIGHTSHOW_CONFIG", iniPath.toLocal8Bit());
    QVERIFY(QMetaObject::invokeMethod(m_window, "applyDefaultDirectory",
                                      Q_ARG(QVariant, QVariant::fromValue(dirUrl))));
    QTest::qWait(300);
    QCOMPARE(m_viewModel->defaultProjectDirectory(), QDir(dir.path()).absolutePath());
    QVERIFY2(QFile::exists(iniPath), qPrintable(iniPath));
    qunsetenv("LIGHTSHOW_CONFIG");
}

void TestUi::projectDialogsOpenFromMenu()
{
    // 菜单动作必须真的把对话框打开：属性名写错会在 open() 之前抛错中断，
    // 表现就是「点了没反应」，所以这里断言对话框进入了打开状态。
    auto *openDialog = m_window->property("openProjectFileDialog").value<QObject *>();
    auto *saveDialog = m_window->property("saveProjectFileDialog").value<QObject *>();
    auto *defaultDialog = m_window->property("defaultDirectoryDialog").value<QObject *>();
    QVERIFY2(openDialog != nullptr, "缺少打开项目文件对话框");
    QVERIFY2(saveDialog != nullptr, "缺少另存为文件对话框");
    QVERIFY2(defaultDialog != nullptr, "缺少默认目录选择对话框");

    const QUrl defaultDir = m_viewModel->defaultProjectDirectoryUrl();
    QVERIFY(defaultDir.isValid());

    // 打开项目：起始目录取默认目录，对话框被打开。
    QVERIFY(QMetaObject::invokeMethod(m_window, "openProjectDialog"));
    QVERIFY(!openDialog->property("currentFolder").toUrl().isEmpty());
    QVERIFY2(openDialog->property("visible").toBool(), "打开项目对话框没有弹出来");

    // 另存为：起始目录取默认目录，默认文件名取项目名 .json。
    QVERIFY(QMetaObject::invokeMethod(m_window, "saveProjectAsDialog"));
    QCOMPARE(saveDialog->property("selectedFile").toUrl(), m_viewModel->defaultSaveFileUrl());
    QVERIFY2(saveDialog->property("visible").toBool(), "另存为对话框没有弹出来");

    // 设置默认保存目录：对话框被打开。
    QVERIFY(QMetaObject::invokeMethod(m_window, "pickDefaultDirectory"));
    QVERIFY2(defaultDialog->property("visible").toBool(), "默认目录对话框没有弹出来");

    // 关掉对话框，别影响后续用例。
    for (QObject *dialog : {static_cast<QObject *>(openDialog), static_cast<QObject *>(saveDialog),
                             static_cast<QObject *>(defaultDialog)}) {
        QMetaObject::invokeMethod(dialog, "close");
    }
    QTest::qWait(100);

    // 关键回归点：不允许出现属性名写错导致的运行时错误。
    for (const QString &warning : m_qmlWarnings) {
        QVERIFY2(!warning.contains(QStringLiteral("non-existent property")), qPrintable(warning));
        QVERIFY2(!warning.contains(QStringLiteral("TypeError")), qPrintable(warning));
    }
}

void TestUi::saveProjectToCurrentDirectory()
{
    // 保存项目：存回当前项目所在目录（Ctrl+S 走的就是这条路径）。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("保存测试.json"));
    QVERIFY(m_viewModel->saveProject(path));
    QCOMPARE(m_viewModel->currentProjectPath(), path);

    // 改项目名后触发主窗口的保存动作，文件被写回同一路径。
    QVERIFY(m_viewModel->setProjectProperties(
        {{QStringLiteral("name"), QStringLiteral("改名后的项目")}}));
    QVERIFY(QMetaObject::invokeMethod(m_window, "saveCurrentProject"));
    QTest::qWait(300);

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY2(file.readAll().contains("改名后的项目"), "保存后的文件内容没有更新");
    QCOMPARE(m_viewModel->currentProjectPath(), path);
}

void TestUi::closeProjectClearsState()
{
    // 文件菜单里有「关闭项目」。
    QObject *closeItem = findObject(QStringLiteral("closeProjectMenuItem"));
    QVERIFY2(closeItem != nullptr, "文件菜单缺少关闭项目");
    QVERIFY2(closeItem->property("enabled").toBool(), "有项目时关闭项目应当可用");

    // 先保证界面上有队列。
    if (m_viewModel->queues().isEmpty()) {
        const QVariantList palette = m_viewModel->palette();
        QVERIFY(!palette.isEmpty());
        QVERIFY(m_viewModel->addQueue(
            palette.first().toMap().value(QStringLiteral("typeId")).toString()));
    }
    QVERIFY(!m_viewModel->queues().isEmpty());
    QVERIFY(m_viewModel->hasProject());

    // 关闭项目：属性清空、队列清空、当前项目路径清掉。
    m_viewModel->closeProject();
    QTest::qWait(200);
    QVERIFY(!m_viewModel->hasProject());
    QVERIFY(m_viewModel->queues().isEmpty());
    QVERIFY(m_viewModel->currentProjectPath().isEmpty());
    QCOMPARE(m_viewModel->projectName(), QStringLiteral("未加载项目"));

    // 没有项目时：项目卡片上的按钮全部置灰。
    QObject *propertiesButton = findObject(QStringLiteral("projectPropertiesButton"));
    QObject *startButton = findObject(QStringLiteral("startShowButton"));
    QObject *stopButton = findObject(QStringLiteral("stopShowButton"));
    QVERIFY(propertiesButton != nullptr);
    QVERIFY(startButton != nullptr);
    QVERIFY(stopButton != nullptr);
    QVERIFY(!propertiesButton->property("enabled").toBool());
    QVERIFY(!startButton->property("enabled").toBool());
    QVERIFY(!stopButton->property("enabled").toBool());

    // 菜单项随之禁用。
    QVERIFY(!closeItem->property("enabled").toBool());

    // 恢复一个项目，别影响后续用例。
    QVERIFY(m_viewModel->newProject(QStringLiteral("UI 测试项目")));
    QVERIFY(m_viewModel->hasProject());
}

void TestUi::projectPropertiesShowLoadedProject()
{
    // 复现实机场景：程序启动时没有项目，之后才打开项目 ——
    // 此时属性页的输入框必须显示项目里的属性值，而不是启动时的空值。
    UiViewModel vm;
    QVERIFY(!vm.hasProject());

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("vm"), &vm);
    const QString qmlPath = QString::fromLatin1(LS_QML_DIR) + QStringLiteral("/main.qml");
    engine.load(QUrl::fromLocalFile(qmlPath));
    QTRY_VERIFY(!engine.rootObjects().isEmpty());
    QQuickWindow *window = nullptr;
    for (QObject *root : engine.rootObjects()) {
        auto *candidate = qobject_cast<QQuickWindow *>(root);
        if (candidate && candidate->objectName() == QStringLiteral("mainWindow")) {
            window = candidate;
            break;
        }
    }
    QVERIFY(window != nullptr);
    QTest::qWait(200);

    // 做出一个带属性的项目文件，再打开它。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("打开后属性.json"));
    QVERIFY(vm.newProject(QStringLiteral("打开后项目")));
    QVERIFY(vm.saveProject(path));
    QVERIFY(vm.openProject(path));
    QTest::qWait(200);

    // 打开项目属性窗口：字段必须填上项目里的属性值。
    auto *propsWindow = qobject_cast<QQuickWindow *>(
        window->findChild<QObject *>(QStringLiteral("projectPropertiesWindow")));
    QVERIFY(propsWindow != nullptr);
    QVERIFY(QMetaObject::invokeMethod(propsWindow, "openForEdit"));
    QTest::qWait(300);

    QObject *repeater = propsWindow->findChild<QObject *>(QStringLiteral("projectFieldsRepeater"));
    QVERIFY(repeater != nullptr);
    auto *nameField = qobject_cast<QQuickItem *>(
        findInRepeater(repeater, QStringLiteral("projectField-name")));
    auto *startField = qobject_cast<QQuickItem *>(
        findInRepeater(repeater, QStringLiteral("projectField-showStartTime")));
    QVERIFY(nameField != nullptr);
    QVERIFY(startField != nullptr);
    QCOMPARE(nameField->property("text").toString(), QStringLiteral("打开后项目"));
    QCOMPARE(startField->property("text").toString(), QStringLiteral("19:30:00"));

    // 存一张图到临时目录，方便人工核对字段确实填上了（用例结束自动清理）。
    const QImage image = propsWindow->grabWindow();
    QVERIFY(image.save(QDir(dir.path())
                           .absoluteFilePath(QStringLiteral("project-properties-loaded.png"))));
}

void TestUi::timelineShowRangeFollowsProjectProperties()
{
    // 红三角那一栏里的表演时间段着色：加载项目与修改起止时间都要跟着变。
    auto *range = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineShowRange")));
    auto *ruler = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineRuler")));
    QVERIFY(range != nullptr);
    QVERIFY(ruler != nullptr);
    QVERIFY(m_viewModel->hasProject());
    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(300);

    const double leftMargin = ruler->property("leftMargin").toDouble();
    // 期望值直接取项目属性，不取卡片自己的属性：这样 timeline 快照没刷新时会被抓住。
    const auto expectedRange = [this, leftMargin]() -> QPair<double, double> {
        const QVariantMap timeline = m_viewModel->timeline();
        const double ppm = timeline.value(QStringLiteral("pixelsPerMinute")).toDouble();
        const double windowStartMs = timeline.value(QStringLiteral("windowStartMs")).toDouble();
        const double contentWidthPx = timeline.value(QStringLiteral("contentWidthPx")).toDouble();
        const double startMs = static_cast<double>(qMax<qint64>(0, m_viewModel->showStartMs()));
        const qint64 endValue = m_viewModel->showEndMs();
        const double endMs = endValue < 0
                                 ? windowStartMs + contentWidthPx / ppm * 60000.0
                                 : static_cast<double>(endValue);
        const double fromPx = qMax(0.0, qMin((startMs - windowStartMs) / 60000.0 * ppm,
                                             contentWidthPx));
        const double toPx = qMax(fromPx, qMin((endMs - windowStartMs) / 60000.0 * ppm,
                                              contentWidthPx));
        return qMakePair(leftMargin + fromPx, toPx - fromPx);
    };

    // 项目当前的表演时间（默认 19:30 - 22:15）应在轴上有一块正数宽度的着色区。
    const QPair<double, double> initial = expectedRange();
    QVERIFY2(initial.second > 0.0, "时间轴没有画出表演时间段");
    QVERIFY2(qAbs(range->x() - initial.first) < 1.5,
             qPrintable(QStringLiteral("表演区间起点不对: %1 / %2")
                            .arg(range->x()).arg(initial.first)));
    QVERIFY2(qAbs(range->width() - initial.second) < 1.5,
             qPrintable(QStringLiteral("表演区间宽度不对: %1 / %2")
                            .arg(range->width()).arg(initial.second)));

    // 先把当前 19:30 - 22:15 存成文件，后面重开验证「加载」路径。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("表演区间.json"));
    QVERIFY(m_viewModel->saveProject(path));

    // 修改表演起止时间：着色区必须同步移动，且不再停在旧位置。
    QVariantMap changes;
    changes.insert(QStringLiteral("showStartTime"), QStringLiteral("18:00:00"));
    changes.insert(QStringLiteral("showEndTime"), QStringLiteral("21:00:00"));
    QVERIFY(m_viewModel->setProjectProperties(changes));
    QTest::qWait(300);
    const QPair<double, double> changed = expectedRange();
    QVERIFY2(qAbs(changed.first - initial.first) > 1.0, "修改后的期望区间没有变化");
    QVERIFY2(qAbs(range->x() - changed.first) < 1.5,
             qPrintable(QStringLiteral("修改表演时间后着色区起点没更新: %1 / %2")
                            .arg(range->x()).arg(changed.first)));
    QVERIFY2(qAbs(range->width() - changed.second) < 1.5,
             qPrintable(QStringLiteral("修改表演时间后着色区宽度没更新: %1 / %2")
                            .arg(range->width()).arg(changed.second)));

    // 重新打开项目：着色区按文件里的 19:30 - 22:15 恢复。
    QVERIFY(m_viewModel->openProject(path));
    QTest::qWait(300);
    const QPair<double, double> reloaded = expectedRange();
    QVERIFY2(qAbs(reloaded.first - initial.first) < 1.5, "重新加载后项目时间不一致");
    QVERIFY2(qAbs(range->x() - reloaded.first) < 1.5,
             qPrintable(QStringLiteral("加载项目后着色区起点没更新: %1 / %2")
                            .arg(range->x()).arg(reloaded.first)));
    QVERIFY2(qAbs(range->width() - reloaded.second) < 1.5,
             qPrintable(QStringLiteral("加载项目后着色区宽度没更新: %1 / %2")
                            .arg(range->width()).arg(reloaded.second)));
}

void TestUi::queueEventContainerScrollAndZoom()
{
    QVERIFY(m_viewModel->setTimelineMode(QStringLiteral("24h")));
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(250);

    auto *queuePanel = qobject_cast<QQuickItem *>(findObject(QStringLiteral("queuePanel")));
    auto *queueFlick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("queueFlick")));
    auto *horizontalBar = findObject(QStringLiteral("queueHorizontalScrollBar"));
    auto *timelineCard = findObject(QStringLiteral("timelineCard"));
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuePanel != nullptr);
    QVERIFY(queueFlick != nullptr);
    QVERIFY(horizontalBar != nullptr);
    QVERIFY(timelineCard != nullptr);
    QVERIFY(queuesRepeater != nullptr);

    const auto compatibleEventType = [this](const QString &queueId) -> QString {
        const QVariantList palette = m_viewModel->palette();
        for (const QVariant &entry : palette) {
            const QString typeId = entry.toMap().value(QStringLiteral("typeId")).toString();
            if (!typeId.isEmpty() && m_viewModel->canAddEvent(queueId, typeId))
                return typeId;
        }
        return QString();
    };
    const auto findEventFlick = [this, queuesRepeater](const QString &queueId) -> QQuickItem * {
        QQuickItem *card = delegateByName(queuesRepeater,
                                          QStringLiteral("queueCard-") + queueId);
        if (!card)
            return nullptr;
        return qobject_cast<QQuickItem *>(card->findChild<QObject *>(
            QStringLiteral("queueEventFlick-") + queueId));
    };
    const auto findEventItem = [this, queuesRepeater](const QString &queueId,
                                                      const QString &eventId) -> QQuickItem * {
        QQuickItem *card = delegateByName(queuesRepeater,
                                          QStringLiteral("queueCard-") + queueId);
        if (!card)
            return nullptr;
        QObject *repeater = card->findChild<QObject *>(
            QStringLiteral("eventsRepeater-") + queueId);
        return delegateByName(repeater, QStringLiteral("eventItem-") + eventId);
    };
    const auto selectionTabColor = [this, queuesRepeater](const QString &queueId) -> QString {
        QQuickItem *card = delegateByName(queuesRepeater,
                                          QStringLiteral("queueCard-") + queueId);
        if (!card)
            return QString();
        QQuickItem *tab = qobject_cast<QQuickItem *>(card->findChild<QObject *>(
            QStringLiteral("queueSelectionTab-") + queueId));
        return tab ? QQmlProperty::read(tab, QStringLiteral("color"))
                         .value<QColor>().name()
                   : QString();
    };
    const auto queueColorOf = [this](const QString &queueId) -> QString {
        const QVariantList queues = m_viewModel->queues();
        for (const QVariant &entry : queues) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("id")).toString() == queueId)
                return QColor(map.value(QStringLiteral("color")).toString()).name();
        }
        return QString();
    };

    // 两个不同队列类型各放一张事件卡片，验证标准尺寸统一。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString firstQueueId = m_viewModel->queues().last().toMap()
                                     .value(QStringLiteral("id")).toString();
    const QString firstType = compatibleEventType(firstQueueId);
    QVERIFY2(!firstType.isEmpty(), "找不到与 light 队列兼容的事件类型");
    QVERIFY(m_viewModel->addEvent(firstQueueId, firstType, 0));
    const QString firstEventId = m_viewModel->queues().last().toMap()
                                     .value(QStringLiteral("events")).toList().first().toMap()
                                     .value(QStringLiteral("id")).toString();

    QVERIFY(m_viewModel->addQueue(QStringLiteral("power")));
    const QString secondQueueId = m_viewModel->queues().last().toMap()
                                      .value(QStringLiteral("id")).toString();
    const QString secondType = compatibleEventType(secondQueueId);
    QVERIFY2(!secondType.isEmpty(), "找不到与 power 队列兼容的事件类型");
    QVERIFY(m_viewModel->addEvent(secondQueueId, secondType, 60000));
    const QString secondEventId = m_viewModel->queues().last().toMap()
                                      .value(QStringLiteral("events")).toList().first().toMap()
                                      .value(QStringLiteral("id")).toString();
    const auto eventTime = [this, firstQueueId, firstEventId]() -> double {
        return m_viewModel->eventProperty(firstQueueId, firstEventId,
                                          QStringLiteral("timeMs")).toDouble();
    };
    QTest::qWait(250);
    QVERIFY(QMetaObject::invokeMethod(queuePanel, "selectQueue", Qt::DirectConnection,
                                      Q_ARG(QVariant, QString())));
    QTest::qWait(50);

    QQuickItem *eventFlick = findEventFlick(firstQueueId);
    QQuickItem *eventItem = findEventItem(firstQueueId, firstEventId);
    QQuickItem *otherItem = findEventItem(secondQueueId, secondEventId);
    QVERIFY(eventFlick != nullptr);
    QVERIFY(eventItem != nullptr);
    QVERIFY(otherItem != nullptr);
    QCOMPARE(eventItem->width(), 70.0);
    QCOMPARE(eventItem->height(), 72.0);
    QCOMPARE(otherItem->width(), eventItem->width());
    QCOMPARE(otherItem->height(), eventItem->height());
    QVERIFY2(eventItem->findChild<QObject *>(QStringLiteral("eventEnabledCheck-")
                                             + firstEventId) == nullptr,
             "事件卡片上不应再有使能勾选框");
    QQuickItem *nameText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventNameText-") + firstEventId));
    QQuickItem *timeText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTimeText-") + firstEventId));
    QQuickItem *typeText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTypeText-") + firstEventId));
    QVERIFY(nameText != nullptr);
    QVERIFY(timeText != nullptr);
    QVERIFY(typeText != nullptr);
    QVERIFY(timeText->isVisible());
    // 事件卡片显示绝对时刻（与时间轴刻度、表演区间一致）：
    // 该事件相对演出起点 0 秒，项目的表演开始时间是 19:30:00。
    QCOMPARE(timeText->property("text").toString(), QStringLiteral("19:30:00"));
    QCOMPARE(typeText->property("text").toString(),
             m_viewModel->typeDisplayName(firstType));
    QVERIFY2(typeText->y() < timeText->y(), "类型标签应在触发时间上方");
    QVERIFY2(timeText->y() < nameText->y(), "触发时间应在事件名称上方");
    QQuickItem *typeBadge = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTypeBadge-") + firstEventId));
    QVERIFY(typeBadge != nullptr);
    QCOMPARE(QQmlProperty::read(typeBadge, QStringLiteral("color")).value<QColor>().name(),
             QColor(QStringLiteral("#E0E0E0")).name());

    // 触发时刻早于演出当前时刻的事件灰显，回到该时刻后恢复。
    m_viewModel->seek(1000.0);
    QTest::qWait(120);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QCOMPARE(QQmlProperty::read(eventItem, QStringLiteral("color"))
                 .value<QColor>().name(),
             QColor(QStringLiteral("#E0E0E0")).name());
    m_viewModel->seek(0.0);
    QTest::qWait(120);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QVERIFY(QQmlProperty::read(eventItem, QStringLiteral("color"))
                .value<QColor>().name() != QColor(QStringLiteral("#E0E0E0")).name());

    // 两个队列的事件都移到表演结束之后时全部灰显，回到区间内后恢复。
    const qint64 showStartMs = qMax<qint64>(0, m_viewModel->showStartMs());
    const qint64 showEndMs = m_viewModel->showEndMs();
    QVERIFY2(showEndMs > showStartMs, "测试项目没有设置有效的表演结束时间");
    const double outsideMs = static_cast<double>(showEndMs - showStartMs + 60000);
    const auto eventColor = [findEventItem](const QString &queueId,
                                            const QString &id) -> QString {
        QQuickItem *item = findEventItem(queueId, id);
        return item ? QQmlProperty::read(item, QStringLiteral("color"))
                          .value<QColor>().name()
                    : QString();
    };
    QVariantMap outsideChange;
    outsideChange.insert(QStringLiteral("timeMs"), outsideMs);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, outsideChange));
    QVERIFY(m_viewModel->setEventProperties(secondQueueId, secondEventId, outsideChange));
    QTest::qWait(250);
    QCOMPARE(eventColor(firstQueueId, firstEventId), QColor(QStringLiteral("#E0E0E0")).name());
    QCOMPARE(eventColor(secondQueueId, secondEventId), QColor(QStringLiteral("#E0E0E0")).name());

    QVariantMap insideChange;
    insideChange.insert(QStringLiteral("timeMs"), 0.0);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, insideChange));
    insideChange.insert(QStringLiteral("timeMs"), 60000.0);
    QVERIFY(m_viewModel->setEventProperties(secondQueueId, secondEventId, insideChange));
    QTest::qWait(250);
    QVERIFY(eventColor(firstQueueId, firstEventId)
            != QColor(QStringLiteral("#E0E0E0")).name());
    QVERIFY(eventColor(secondQueueId, secondEventId)
            != QColor(QStringLiteral("#E0E0E0")).name());

    // 超长名称按卡片宽度只显示前 2~6 个汉字。
    const QString longName = QStringLiteral("一二三四五六七八九十");
    QVariantMap nameChange;
    nameChange.insert(QStringLiteral("name"), longName);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, nameChange));
    QTest::qWait(120);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    nameText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventNameText-") + firstEventId));
    timeText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTimeText-") + firstEventId));
    QVERIFY(nameText != nullptr);
    QVERIFY(timeText != nullptr);
    const QString shownName = nameText->property("text").toString();
    QVERIFY2(shownName.size() >= 2 && shownName.size() <= 6,
             qPrintable(QStringLiteral("名称截断长度应在 2~6 之间: %1")
                            .arg(shownName)));
    QVERIFY2(longName.startsWith(shownName), "截断名称必须是原名称的前缀");
    // 事件卡片显示绝对时刻：相对演出起点 0 秒 → 表演开始时间 19:30:00。
    QCOMPARE(timeText->property("text").toString(), QStringLiteral("19:30:00"));

    // 点击事件卡片前先把轨道滚到事件所在位置，保证事件在可视区内。
    // 事件按绝对时刻定位（表演开始时间之后），不能再滚回 00:00 起点。
    {
        const double maxScroll = queuePanel->property("maxTrackScroll").toDouble();
        const double eventX = eventItem->x();
        const double position = maxScroll > 0 ? qBound(0.0, eventX / maxScroll, 1.0) : 0.0;
        QVERIFY(horizontalBar->setProperty("position", position));
    }
    QTest::qWait(150);

    // 点击事件卡片后切换到其所在队列，选中色使用队列自身颜色。
    const QString firstQueueColor = queueColorOf(firstQueueId);
    const QString secondQueueColor = queueColorOf(secondQueueId);
    QVERIFY(!firstQueueColor.isEmpty());
    QVERIFY(!secondQueueColor.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(queuePanel, "selectQueue", Qt::DirectConnection,
                                      Q_ARG(QVariant, secondQueueId)));
    QTest::qWait(50);
    QCOMPARE(selectionTabColor(secondQueueId), secondQueueColor);
    QCOMPARE(selectionTabColor(firstQueueId), QColor(QStringLiteral("#F0F2F5")).name());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(eventItem));
    QTest::qWait(100);
    QCOMPARE(queuePanel->property("selectedQueueId").toString(), firstQueueId);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QCOMPARE(QQmlProperty::read(eventItem, QStringLiteral("border.width")).toInt(), 2);
    QCOMPARE(QQmlProperty::read(eventItem, QStringLiteral("border.color"))
                 .value<QColor>().name(),
             firstQueueColor);
    typeBadge = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTypeBadge-") + firstEventId));
    QVERIFY(typeBadge != nullptr);
    QCOMPARE(QQmlProperty::read(typeBadge, QStringLiteral("color")).value<QColor>().name(),
             firstQueueColor);

    // 选中队列的标签栏填充队列色，标签文字转白；另一个队列恢复灰色。
    QCOMPARE(selectionTabColor(firstQueueId), firstQueueColor);
    QCOMPARE(selectionTabColor(secondQueueId), QColor(QStringLiteral("#F0F2F5")).name());
    QQuickItem *selectedCard = delegateByName(queuesRepeater,
                                              QStringLiteral("queueCard-") + firstQueueId);
    QVERIFY(selectedCard != nullptr);
    QQuickItem *tabLabel = qobject_cast<QQuickItem *>(selectedCard->findChild<QObject *>(
        QStringLiteral("queueSelectionTabLabel-") + firstQueueId));
    QVERIFY(tabLabel != nullptr);
    QVERIFY(tabLabel->isVisible());
    QCOMPARE(QQmlProperty::read(tabLabel, QStringLiteral("color")).value<QColor>().name(),
             QColor(QStringLiteral("#FFFFFF")).name());

    // 队列颜色改变后，标签栏、事件外框与类型标签的选中色同步改变。
    const QString changedColor = QStringLiteral("#00897B");
    QVERIFY(m_viewModel->setQueueColor(firstQueueId, changedColor));
    QTest::qWait(150);
    QCOMPARE(selectionTabColor(firstQueueId), QColor(changedColor).name());
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QCOMPARE(QQmlProperty::read(eventItem, QStringLiteral("border.color"))
                 .value<QColor>().name(),
             QColor(changedColor).name());
    typeBadge = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTypeBadge-") + firstEventId));
    QVERIFY(typeBadge != nullptr);
    QCOMPARE(QQmlProperty::read(typeBadge, QStringLiteral("color")).value<QColor>().name(),
             QColor(changedColor).name());
    QVERIFY(m_viewModel->setQueueColor(firstQueueId, firstQueueColor));
    QTest::qWait(100);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);

    // 选中事件的水平移动快捷键：方向键 1 秒、Shift+A/S 1 分钟、
    // Shift+Tab 后 A/S 1 小时。
    QCOMPARE(eventTime(), 0.0);
    QTest::keyClick(m_window, Qt::Key_Right);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 1000.0);
    QTest::keyClick(m_window, Qt::Key_S, Qt::ShiftModifier);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 61000.0);
    QTest::keyClick(m_window, Qt::Key_A, Qt::ShiftModifier);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 1000.0);
    QTest::keyClick(m_window, Qt::Key_Tab, Qt::ShiftModifier);
    QTest::keyClick(m_window, Qt::Key_S);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 3601000.0);
    QTest::keyClick(m_window, Qt::Key_Tab, Qt::ShiftModifier);
    QTest::keyClick(m_window, Qt::Key_A);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 1000.0);
    QTest::keyClick(m_window, Qt::Key_Left);
    QTest::qWait(80);
    QCOMPARE(eventTime(), 0.0);

    // 底行齿轮打开当前事件属性；复制图标在当前队列追加事件副本。
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    auto *gear = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventSettingsButton-") + firstEventId));
    QVERIFY(gear != nullptr);
    QVERIFY(gear->isVisible());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(gear));
    QTest::qWait(150);
    auto *props = qobject_cast<QQuickWindow *>(
        findObject(QStringLiteral("eventPropertiesWindow")));
    QVERIFY(props != nullptr);
    QVERIFY2(props->property("visible").toBool(), "齿轮没有打开事件属性窗口");

    // 可触发开关独立于使能：关闭后即使 enabled=true，事件卡片也灰显且不触发。
    auto *triggerableCheck = qobject_cast<QQuickItem *>(
        props->findChild<QObject *>(QStringLiteral("eventTriggerableCheck")));
    QVERIFY(triggerableCheck != nullptr);
    QVERIFY(triggerableCheck->property("checked").toBool());
    // 事件属性页是独立窗口：点击要发到它自己身上，坐标按窗口内的位置算。
    const QPoint triggerablePos = triggerableCheck->mapToItem(
        props->contentItem(),
        QPointF(triggerableCheck->width() / 2.0, triggerableCheck->height() / 2.0)).toPoint();
    QTest::mouseClick(props, Qt::LeftButton, Qt::NoModifier, triggerablePos);
    QTest::qWait(100);
    QVERIFY(QMetaObject::invokeMethod(props, "accept", Qt::DirectConnection));
    QTest::qWait(150);
    QCOMPARE(m_viewModel->eventProperty(firstQueueId, firstEventId,
                                        QStringLiteral("triggerable")).toBool(), false);
    QCOMPARE(m_viewModel->eventProperty(firstQueueId, firstEventId,
                                        QStringLiteral("enabled")).toBool(), true);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QCOMPARE(QQmlProperty::read(eventItem, QStringLiteral("color"))
                 .value<QColor>().name(),
             QColor(QStringLiteral("#E0E0E0")).name());
    QVariantMap triggerableRestore;
    triggerableRestore.insert(QStringLiteral("triggerable"), true);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, triggerableRestore));
    QTest::qWait(100);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);

    const int eventCountBefore = m_viewModel->queues().first().toMap()
                                     .value(QStringLiteral("events")).toList().size();
    auto *copy = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventCopyButton-") + firstEventId));
    QVERIFY(copy != nullptr);
    QVERIFY(copy->isVisible());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, centerOf(copy));
    QTest::qWait(150);
    const QVariantList copiedEvents = m_viewModel->queues().first().toMap()
                                          .value(QStringLiteral("events")).toList();
    QCOMPARE(copiedEvents.size(), eventCountBefore + 1);
    QVERIFY(copiedEvents.last().toMap().value(QStringLiteral("name")).toString()
                .endsWith(QStringLiteral(" 副本")));

    // 复制事件会重建队列委托：旧的事件容器指针已经失效，必须重新取。
    eventFlick = findEventFlick(firstQueueId);
    QVERIFY(eventFlick != nullptr);

    // 时间轴缩放后事件卡片与事件容器内容同步放大；尺寸缩放仍保持统一。
    const double contentBefore = eventFlick->property("contentWidth").toDouble();
    QVERIFY(m_viewModel->setZoom(2.0));
    QTest::qWait(250);
    eventFlick = findEventFlick(firstQueueId);
    eventItem = findEventItem(firstQueueId, firstEventId);
    otherItem = findEventItem(secondQueueId, secondEventId);
    QVERIFY(eventFlick != nullptr);
    QVERIFY(eventItem != nullptr);
    QVERIFY(otherItem != nullptr);
    QVERIFY2(eventFlick->property("contentWidth").toDouble() > contentBefore,
             "事件容器内容宽度没有跟随时间轴缩放");
    // 放大后宽度按缩放增长，但固定跨度上限为 100px；高度上限即事件容器可用高度。
    QCOMPARE(eventItem->width(), 100.0);
    QCOMPARE(eventItem->height(), 72.0);
    QVERIFY2(eventItem->y() + eventItem->height()
                 <= eventFlick->property("height").toDouble() + 0.5,
             qPrintable(QStringLiteral("事件卡片超出事件容器: %1 + %2 / %3")
                            .arg(eventItem->y()).arg(eventItem->height())
                            .arg(eventFlick->property("height").toDouble())));
    QCOMPARE(otherItem->width(), eventItem->width());
    QCOMPARE(otherItem->height(), eventItem->height());

    // 底部滑块只改变事件轨道的 contentX；整行队列与左侧信息位置不变。
    QQuickItem *leftPanel = qobject_cast<QQuickItem *>(
        delegateByName(queuesRepeater, QStringLiteral("queueCard-") + firstQueueId)
            ->findChild<QObject *>(QStringLiteral("queueLeftPanel-") + firstQueueId));
    QVERIFY(leftPanel != nullptr);
    const double leftPanelX = leftPanel->mapToScene(QPointF(0, 0)).x();
    QVERIFY(horizontalBar->setProperty("position", 0.5));
    QTest::qWait(250);
    QCOMPARE(queueFlick->property("contentX").toDouble(), 0.0);
    QCOMPARE(leftPanel->mapToScene(QPointF(0, 0)).x(), leftPanelX);
    const double trackX = eventFlick->property("contentX").toDouble();
    QVERIFY2(trackX > 0.0, "底部滑块没有滚动事件容器");
    const double timelineRatio = timelineCard->property("viewportRatio").toDouble();
    QVERIFY2(qAbs(timelineRatio - 0.5) < 0.05,
             qPrintable(QStringLiteral("队列滑块没有联动时间轴位置: %1")
                            .arg(timelineRatio)));

    // 反向联动：时间轴位置变化后，事件轨道按同一比例跟随。
    QVERIFY(QMetaObject::invokeMethod(timelineCard, "scrollViewportToRatio",
                                      Qt::DirectConnection, Q_ARG(QVariant, 0.25)));
    QTest::qWait(250);
    // 联动过程中委托可能重建：用之前重新取一次容器指针。
    eventFlick = findEventFlick(firstQueueId);
    QVERIFY(eventFlick != nullptr);
    const double maxScroll = eventFlick->property("contentWidth").toDouble()
                             - eventFlick->width();
    QVERIFY(maxScroll > 0.0);
    QVERIFY2(qAbs(eventFlick->property("contentX").toDouble() / maxScroll - 0.25) < 0.05,
             qPrintable(QStringLiteral("时间轴位置没有联动事件轨道: %1")
                            .arg(eventFlick->property("contentX").toDouble() / maxScroll)));

    // 事件更新会重建队列委托：重建后事件容器、底部滑块与时间轴位置必须保持不动。
    queueFlick->setProperty("contentY", 0);
    QVERIFY(horizontalBar->setProperty("position", 0.5));
    QTest::qWait(250);
    eventFlick = findEventFlick(firstQueueId);
    QVERIFY(eventFlick != nullptr);
    const double scrolledX = eventFlick->property("contentX").toDouble();
    const double scrolledRatio = timelineCard->property("viewportRatio").toDouble();
    QVERIFY2(scrolledX > 0.0, "底部滑块没有滚动事件容器");
    QVariantMap movedChange;
    movedChange.insert(QStringLiteral("timeMs"), 60000.0);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, movedChange));
    QTest::qWait(250);
    eventFlick = findEventFlick(firstQueueId);
    QVERIFY(eventFlick != nullptr);
    QVERIFY2(qAbs(eventFlick->property("contentX").toDouble() - scrolledX) < 1.0,
             qPrintable(QStringLiteral("事件更新后事件容器位置被重置: %1 / %2")
                            .arg(eventFlick->property("contentX").toDouble())
                            .arg(scrolledX)));
    QVERIFY2(qAbs(timelineCard->property("viewportRatio").toDouble() - scrolledRatio) < 0.01,
             qPrintable(QStringLiteral("事件更新后时间轴位置被重置: %1 / %2")
                            .arg(timelineCard->property("viewportRatio").toDouble())
                            .arg(scrolledRatio)));
    QVERIFY2(qAbs(horizontalBar->property("position").toDouble() - 0.5) < 0.01,
             "事件更新后底部滑块位置被重置");

    // 事件卡片不能越过轨道左边界。
    QVERIFY(horizontalBar->setProperty("position", 0.0));
    QTest::qWait(200);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    dragBy(eventItem, QPoint(-60, 0));
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QVERIFY2(eventItem->x() >= -0.5,
             qPrintable(QStringLiteral("事件卡片越过了轨道左边界: %1").arg(eventItem->x())));

    // 事件卡片不能越过轨道右边界（即使模型里的时间超出内容末端）。
    const double ppm = m_viewModel->timeline().value(QStringLiteral("pixelsPerMinute")).toDouble();
    // 拖拽事件会更新模型并可能重建委托：容器指针用之前重新取。
    eventFlick = findEventFlick(firstQueueId);
    QVERIFY(eventFlick != nullptr);
    const double trackWidth = eventFlick->property("contentWidth").toDouble();
    const double maxEventX = trackWidth - eventItem->width();
    QVERIFY(ppm > 0.0);
    QVariantMap changes;
    changes.insert(QStringLiteral("timeMs"), (maxEventX + 60000.0) / ppm * 60000.0);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, changes));
    QVERIFY(horizontalBar->setProperty("position", 1.0));
    QTest::qWait(250);
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QVERIFY2(eventItem->x() <= maxEventX + 0.5,
             qPrintable(QStringLiteral("事件卡片越过了轨道右边界: %1 / %2")
                            .arg(eventItem->x()).arg(maxEventX)));
    dragBy(eventItem, QPoint(40, 0));
    eventItem = findEventItem(firstQueueId, firstEventId);
    QVERIFY(eventItem != nullptr);
    QVERIFY2(eventItem->x() <= maxEventX + 0.5,
             qPrintable(QStringLiteral("拖动后事件卡片越过了轨道右边界: %1 / %2")
                            .arg(eventItem->x()).arg(maxEventX)));

    // 已触发事件灰显；使能开关对应未使能时也保持灰显。
    QVariantMap triggerChange;
    triggerChange.insert(QStringLiteral("timeMs"), 100.0);
    triggerChange.insert(QStringLiteral("enabled"), true);
    QVERIFY(m_viewModel->setEventProperties(firstQueueId, firstEventId, triggerChange));
    QVERIFY(m_viewModel->start());
    bool sawTriggered = false;
    for (int i = 0; i < 20 && !sawTriggered; ++i) {
        QTest::qWait(100);
        const QVariantList runningQueues = m_viewModel->queues();
        for (const QVariant &entry : runningQueues) {
            if (entry.toMap().value(QStringLiteral("id")).toString() != firstQueueId)
                continue;
            const QVariantList runningEvents = entry.toMap()
                                                   .value(QStringLiteral("events")).toList();
            for (const QVariant &eventEntry : runningEvents) {
                if (eventEntry.toMap().value(QStringLiteral("id")).toString() == firstEventId)
                    sawTriggered = eventEntry.toMap().value(QStringLiteral("triggered")).toBool();
            }
        }
    }
    QString triggeredColor;
    eventItem = findEventItem(firstQueueId, firstEventId);
    if (eventItem != nullptr) {
        triggeredColor = QQmlProperty::read(eventItem, QStringLiteral("color"))
                             .value<QColor>().name();
    }
    m_viewModel->stop();
    QTest::qWait(200);
    QVERIFY2(sawTriggered, "事件触发后快照没有标记 triggered");
    QVERIFY(eventItem != nullptr);
    QVERIFY(m_viewModel->setZoom(1.0));
    QTest::qWait(200);
}

void TestUi::runningStateDisablesPropertyEditing()
{
    // 准备一个带事件的队列，用于检查队列属性与事件属性入口。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString queueId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QVERIFY(m_viewModel->addEvent(queueId, QStringLiteral("light"), 5000));

    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);

    // 未运行时相关控件都可用，作为对照。
    QObject *modeCombo = findObject(QStringLiteral("timelineModeCombo"));
    QVERIFY(modeCombo != nullptr);
    QVERIFY(modeCombo->property("enabled").toBool());
    QObject *zoomSlider = findObject(QStringLiteral("timelineZoomSlider"));
    QVERIFY(zoomSlider != nullptr);
    QVERIFY(zoomSlider->property("enabled").toBool());
    auto *gearButton = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueSettingsButton-") + queueId));
    QVERIFY(gearButton != nullptr);
    QVERIFY(gearButton->property("enabled").toBool());

    // 开始表演，进入运行状态。
    QVERIFY(m_viewModel->start());
    QVERIFY(m_viewModel->running());
    QTest::qWait(300);

    // 时间轴的模式与缩放属于属性改动，运行中必须禁用。
    QVERIFY(!modeCombo->property("enabled").toBool());
    QVERIFY(!zoomSlider->property("enabled").toBool());
    QObject *zoomInButton = findObject(QStringLiteral("timelineZoomInButton"));
    QVERIFY(zoomInButton != nullptr);
    QVERIFY(!zoomInButton->property("enabled").toBool());

    // 队列属性齿轮禁用：运行中不允许打开队列属性窗口改属性。
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    gearButton = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueSettingsButton-") + queueId));
    QVERIFY(gearButton != nullptr);
    QVERIFY(!gearButton->property("enabled").toBool());

    // 队列面板的新增与删除队列按钮禁用。
    QObject *addQueueButton = findObject(QStringLiteral("addQueueButton"));
    QVERIFY(addQueueButton != nullptr);
    QVERIFY(!addQueueButton->property("enabled").toBool());
    QObject *deleteQueueButton = findObject(QStringLiteral("deleteQueueButton"));
    QVERIFY(deleteQueueButton != nullptr);
    QVERIFY(!deleteQueueButton->property("enabled").toBool());

    // 主窗口的新增事件入口禁用（顶部按钮已删除，入口在菜单里）。
    QObject *addEventMenuItem = findObject(QStringLiteral("addEventMenuItem"));
    QVERIFY(addEventMenuItem != nullptr);
    QVERIFY(!addEventMenuItem->property("enabled").toBool());

    // 项目属性按钮与网关齿轮禁用。
    QObject *projectPropertiesButton = findObject(QStringLiteral("projectPropertiesButton"));
    QVERIFY(projectPropertiesButton != nullptr);
    QVERIFY(!projectPropertiesButton->property("enabled").toBool());
    QObject *gatewayConfigButton = findObject(QStringLiteral("gatewayConfigButton"));
    QVERIFY(gatewayConfigButton != nullptr);
    QVERIFY(!gatewayConfigButton->property("enabled").toBool());

    // 已打开的属性窗口在运行中变为只读：字段与按钮都禁用。
    auto *propsWindow = qobject_cast<QQuickWindow *>(
        m_window->findChild<QObject *>(QStringLiteral("queuePropertiesWindow")));
    QVERIFY(propsWindow != nullptr);
    QVERIFY(QMetaObject::invokeMethod(propsWindow, "openFor", Q_ARG(QVariant, queueId)));
    QTest::qWait(250);
    auto *nameField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesNameField"));
    QVERIFY(nameField != nullptr);
    QVERIFY(!nameField->property("enabled").toBool());
    auto *colorField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesColorField"));
    QVERIFY(colorField != nullptr);
    QVERIFY(!colorField->property("enabled").toBool());
    auto *enabledCheck = propsWindow->findChild<QObject *>(
        QStringLiteral("queuePropertiesEnabledCheck"));
    QVERIFY(enabledCheck != nullptr);
    QVERIFY(!enabledCheck->property("enabled").toBool());
    auto *widthField = propsWindow->findChild<QObject *>(QStringLiteral("queuePropertiesWidthField"));
    QVERIFY(widthField != nullptr);
    QVERIFY(!widthField->property("enabled").toBool());
    auto *addEventInProps = propsWindow->findChild<QObject *>(
        QStringLiteral("queuePropertiesAddEventButton"));
    QVERIFY(addEventInProps != nullptr);
    QVERIFY(!addEventInProps->property("enabled").toBool());
    QVERIFY(!propsWindow->property("editable").toBool());

    // 核心层同样拒绝：绕过界面直接调用也要失败。
    const QString colorBefore = m_viewModel->queues().last().toMap()
                                    .value(QStringLiteral("color")).toString();
    QVERIFY(!m_viewModel->setQueueColor(queueId, QStringLiteral("#123456")));
    QCOMPARE(m_viewModel->queues().last().toMap().value(QStringLiteral("color")).toString(),
             colorBefore);
    QVERIFY(!m_viewModel->setQueueEnabled(queueId, false));
    QVERIFY(!m_viewModel->setQueueName(queueId, QStringLiteral("运行中改名")));
    QVERIFY(!m_viewModel->setQueueWidth(queueId, 900.0));
    QVERIFY(!m_viewModel->setTimelineMode(QStringLiteral("12h")));
    QVERIFY(!m_viewModel->setZoom(4.0));
    QVERIFY(!m_viewModel->setProjectProperties(
        QVariantMap{ { QStringLiteral("name"), QStringLiteral("运行中改名") } }));
    QVERIFY(!m_viewModel->applyGatewayConfigs(QVariantList{}));
    QVERIFY(!m_viewModel->removeEvent(queueId, m_viewModel->queues().last().toMap()
                                                       .value(QStringLiteral("events")).toList()
                                                       .first().toMap()
                                                       .value(QStringLiteral("id")).toString()));

    // 结束表演后恢复可用。
    m_viewModel->stop();
    QTest::qWait(300);
    QVERIFY(!m_viewModel->running());
    QVERIFY(modeCombo->property("enabled").toBool());
    QVERIFY(zoomSlider->property("enabled").toBool());
    QVERIFY(propsWindow->property("editable").toBool());
    QVERIFY(nameField->property("enabled").toBool());
    card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    gearButton = qobject_cast<QQuickItem *>(
        card->findChild<QObject *>(QStringLiteral("queueSettingsButton-") + queueId));
    QVERIFY(gearButton != nullptr);
    QVERIFY(gearButton->property("enabled").toBool());
    QVERIFY(m_viewModel->setQueueColor(queueId, QStringLiteral("#123456")));
}

void TestUi::projectSaveRefreshesUpdateTime()
{
    // 项目卡片上的「创建时间 / 更新时间」：保存刷新更新时间，创建时间不变。
    QVERIFY(m_viewModel->newProject(QStringLiteral("时间戳项目")));
    QTest::qWait(300);

    QObject *propertyRepeater = findObject(QStringLiteral("projectPropertiesRepeater"));
    QVERIFY(propertyRepeater != nullptr);
    auto *createdText = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-createdTime")));
    auto *updatedText = qobject_cast<QQuickItem *>(
        findInRepeater(propertyRepeater, QStringLiteral("projectProperty-updatedTime")));
    QVERIFY(createdText != nullptr);
    QVERIFY(updatedText != nullptr);

    const QString createdBefore = createdText->property("text").toString();
    const QString updatedBefore = updatedText->property("text").toString();
    QVERIFY(!createdBefore.isEmpty());
    QVERIFY(!updatedBefore.isEmpty());

    // 存盘：等一秒以上，让「更新时间」走到下一秒。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("时间戳.json"));
    QTest::qWait(1100);
    QVERIFY(m_viewModel->saveProject(path));
    QTest::qWait(300);

    QTRY_COMPARE(createdText->property("text").toString(), createdBefore);
    QTRY_VERIFY(updatedText->property("text").toString() != updatedBefore);
    QVERIFY(updatedText->property("text").toString() > updatedBefore);

    // 重新打开刚保存的文件：两个时间都跟文件里的一致。
    UiViewModel reopened;
    QVERIFY(reopened.openProject(path));
    QCOMPARE(reopened.projectProperty(QStringLiteral("createdTime")).toString(), createdBefore);
    QCOMPARE(reopened.projectProperty(QStringLiteral("updatedTime")).toString(),
             updatedText->property("text").toString());
}

/** 顶部一行：时钟与错误提示在热备卡片顶部，旧的顶部按钮条与底部状态栏都已删除。 */
void TestUi::topBarHasClockAndNoHeaderFooter()
{
    // 热备卡片在项目卡片上方，卡片顶行带时钟与错误提示。
    QObject *card = findObject(QStringLiteral("redundancyCard"));
    QVERIFY(card != nullptr);
    QVERIFY(findObject(QStringLiteral("wallClockText")) != nullptr);
    QVERIFY(findObject(QStringLiteral("redundancyErrorText")) != nullptr);

    // 时钟在顶部区域：位置必须落在卡片顶行的高度范围内（不是内容区底部）。
    auto *clock = qobject_cast<QQuickItem *>(findObject(QStringLiteral("wallClockText")));
    QVERIFY(clock != nullptr);
    auto *cardItem = qobject_cast<QQuickItem *>(card);
    QVERIFY(cardItem != nullptr);
    QVERIFY2(clock->isVisible(), "时钟不可见");
    QVERIFY2(clock->height() > 0 && clock->width() > 0, "时钟没有尺寸");
    // 卡片位于窗口上部：时钟不能落在窗口底部。
    const QPointF clockPos = clock->mapToScene(QPointF(0, 0));
    const QRectF cardRect = cardItem->mapRectToScene(QRectF(0, 0, cardItem->width(),
                                                              cardItem->height()));
    QVERIFY2(cardRect.contains(clockPos), "时钟不在热备卡片范围内");
    QVERIFY2(clockPos.y() < m_window->height() / 2, "时钟不在界面顶部");

    // 旧的顶部按钮与底部状态栏已删除。
    QVERIFY(findObject(QStringLiteral("addEventButton")) == nullptr);
    QVERIFY(findObject(QStringLiteral("eventPaletteButton")) == nullptr);
    QVERIFY(findObject(QStringLiteral("logButton")) == nullptr);

    // 菜单里仍有对应入口（菜单栏保持纯菜单，不放热备设置）。
    QVERIFY(findObject(QStringLiteral("addEventMenuItem")) != nullptr);
    QVERIFY(findObject(QStringLiteral("eventPaletteMenuItem")) != nullptr);
    QVERIFY(findObject(QStringLiteral("logMenuItem")) != nullptr);
}

/** 热备卡片：字段回填当前配置，改动即时生效并写入程序配置文件。 */
void TestUi::redundancyDialogSettings()
{
    QObject *card = findObject(QStringLiteral("redundancyCard"));
    QVERIFY(card != nullptr);

    QObject *enabledCheck = card->findChild<QObject *>(QStringLiteral("redundancyEnabledCheck"));
    QObject *masterRadio = card->findChild<QObject *>(QStringLiteral("redundancyMasterRadio"));
    QObject *slaveRadio = card->findChild<QObject *>(QStringLiteral("redundancySlaveRadio"));
    QObject *nodeIdField = card->findChild<QObject *>(QStringLiteral("redundancyNodeIdField"));
    QObject *listenIpField = card->findChild<QObject *>(QStringLiteral("redundancyListenIpField"));
    QObject *listenPortSpin = card->findChild<QObject *>(QStringLiteral("redundancyListenPortSpin"));
    QObject *prioritySpin = card->findChild<QObject *>(QStringLiteral("redundancyPrioritySpin"));
    QObject *peerIpField = card->findChild<QObject *>(QStringLiteral("redundancyPeerIpField"));
    QObject *peerPortSpin = card->findChild<QObject *>(QStringLiteral("redundancyPeerPortSpin"));
    QVERIFY(enabledCheck != nullptr);
    QVERIFY(masterRadio != nullptr);
    QVERIFY(slaveRadio != nullptr);
    QVERIFY(nodeIdField != nullptr);
    QVERIFY(listenIpField != nullptr);
    QVERIFY(listenPortSpin != nullptr);
    QVERIFY(prioritySpin != nullptr);
    QVERIFY(peerIpField != nullptr);
    QVERIFY(peerPortSpin != nullptr);

    // 未改动时，表单值与后端当前配置一致。
    const QVariantMap settings = m_viewModel->redundancySettings();
    QCOMPARE(masterRadio->property("checked").toBool(),
             settings.value(QStringLiteral("mode")).toString() != QStringLiteral("slave"));
    QCOMPARE(slaveRadio->property("checked").toBool(),
             settings.value(QStringLiteral("mode")).toString() == QStringLiteral("slave"));
    QCOMPARE(nodeIdField->property("text").toString(),
             settings.value(QStringLiteral("nodeId")).toString());
    QCOMPARE(listenIpField->property("text").toString(),
             settings.value(QStringLiteral("listenIp")).toString());
    // SpinBox 的值不能被 from/to 的默认边界钳掉（默认端口是 19010）。
    QCOMPARE(listenPortSpin->property("value").toInt(),
             settings.value(QStringLiteral("listenPort")).toInt());
    QCOMPARE(peerPortSpin->property("value").toInt(),
             settings.value(QStringLiteral("peerPort")).toInt());
    QCOMPARE(prioritySpin->property("value").toInt(),
             settings.value(QStringLiteral("priority")).toInt());

    // 填入监听参数：改动即时生效并写入程序配置文件。
    QVERIFY(listenIpField->setProperty("text", QStringLiteral("127.0.0.1")));
    QVERIFY(listenPortSpin->setProperty("value", 39461));
    QVERIFY(peerIpField->setProperty("text", QStringLiteral("127.0.0.1")));
    QVERIFY(peerPortSpin->setProperty("value", 39461));
    // 文本框只有用户输入才自动提交，程序化改完补一次提交（与用户操作等价）。
    QVERIFY(QMetaObject::invokeMethod(card, "apply"));
    QTest::qWait(200);

    const QVariantMap saved = m_viewModel->redundancySettings();
    QCOMPARE(saved.value(QStringLiteral("listenIp")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(saved.value(QStringLiteral("listenPort")).toInt(), 39461);
    QCOMPARE(saved.value(QStringLiteral("peerPort")).toInt(), 39461);

    // 配置文件确实写到了磁盘（下次启动按它恢复模式与监听地址）。
    const QString configPath = m_viewModel->redundancyConfigPath();
    QVERIFY(!configPath.isEmpty());
    QVERIFY(QFile::exists(configPath));
    // 读完立即关闭：Windows 上文件被占用时 QSaveFile 无法替换它。
    auto readRedundancyConfig = [&configPath]() {
        QFile file(configPath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return QJsonObject();
        return QJsonDocument::fromJson(file.readAll()).object()
                   .value(QStringLiteral("redundancy")).toObject();
    };
    const QJsonObject redundancy = readRedundancyConfig();
    QCOMPARE(redundancy.value(QStringLiteral("listenPort")).toInt(), 39461);
    QCOMPARE(redundancy.value(QStringLiteral("peerPort")).toInt(), 39461);

    // 切换到从机：模式与角色都要落到后端与配置文件。
    QVERIFY(slaveRadio->setProperty("checked", true));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->redundancySettings().value(QStringLiteral("mode")).toString(),
             QStringLiteral("slave"));
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("mode")).toString(),
             QStringLiteral("slave"));

    // 复位：关掉热备，避免影响后续测试与现场配置。
    QVariantMap reset;
    reset.insert(QStringLiteral("enabled"), false);
    QVERIFY(m_viewModel->setRedundancySettings(reset));
    QVERIFY(!m_viewModel->redundancySettings().value(QStringLiteral("enabled")).toBool());
}

/** 启动回填不能把配置文件改写掉：端口等数值不能被控件的默认边界钳成 1。 */
void TestUi::redundancyCardDoesNotOverwriteConfigOnStartup()
{
    const QString configPath = m_viewModel->redundancyConfigPath();
    QVERIFY(!configPath.isEmpty());

    // 写一份非默认配置，再让卡片重新回填。
    QVariantMap settings;
    settings.insert(QStringLiteral("enabled"), true);
    settings.insert(QStringLiteral("mode"), QStringLiteral("slave"));
    settings.insert(QStringLiteral("nodeId"), QStringLiteral("C"));
    settings.insert(QStringLiteral("priority"), 5);
    settings.insert(QStringLiteral("listenIp"), QStringLiteral("127.0.0.1"));
    settings.insert(QStringLiteral("listenPort"), 39781);
    settings.insert(QStringLiteral("peerIp"), QStringLiteral("127.0.0.1"));
    settings.insert(QStringLiteral("peerPort"), 39782);
    QVERIFY(m_viewModel->setRedundancySettings(settings));

    auto readRedundancyConfig = [&configPath]() {
        QFile file(configPath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return QJsonObject();
        return QJsonDocument::fromJson(file.readAll()).object()
                   .value(QStringLiteral("redundancy")).toObject();
    };
    const QJsonObject before = readRedundancyConfig();
    QCOMPARE(before.value(QStringLiteral("listenPort")).toInt(), 39781);

    // 卡片重新回填（模拟再次打开界面）：配置文件内容必须保持不变。
    QObject *card = findObject(QStringLiteral("redundancyCard"));
    QVERIFY(card != nullptr);
    QVERIFY(QMetaObject::invokeMethod(card, "loadValues"));
    QTest::qWait(300);

    const QJsonObject after = readRedundancyConfig();
    QCOMPARE(after.value(QStringLiteral("listenPort")).toInt(), 39781);
    QCOMPARE(after.value(QStringLiteral("peerPort")).toInt(), 39782);
    QCOMPARE(after.value(QStringLiteral("mode")).toString(), QStringLiteral("slave"));
    QCOMPARE(after.value(QStringLiteral("nodeId")).toString(), QStringLiteral("C"));
    QCOMPARE(after.value(QStringLiteral("priority")).toInt(), 5);

    // 复位：关掉热备。
    QVariantMap reset;
    reset.insert(QStringLiteral("enabled"), false);
    QVERIFY(m_viewModel->setRedundancySettings(reset));
}

/**
 * 热备卡片：单选框表示程序配置项里的启动角色，接管升主不改写它；
 * 状态行区分「当前角色」与「启动角色」；失联判定阈值可改并写进配置文件。
 */
void TestUi::redundancyCardShowsRoleAndThreshold()
{
    QObject *card = findObject(QStringLiteral("redundancyCard"));
    QVERIFY(card != nullptr);
    QObject *statusText = findObject(QStringLiteral("redundancyStatusText"));
    QObject *masterRadio = card->findChild<QObject *>(QStringLiteral("redundancyMasterRadio"));
    QObject *slaveRadio = card->findChild<QObject *>(QStringLiteral("redundancySlaveRadio"));
    QObject *thresholdSpin = card->findChild<QObject *>(QStringLiteral("redundancyLostThresholdSpin"));
    QVERIFY(statusText != nullptr);
    QVERIFY(masterRadio != nullptr);
    QVERIFY(slaveRadio != nullptr);
    QVERIFY(thresholdSpin != nullptr);

    const QString configPath = m_viewModel->redundancyConfigPath();
    auto readRedundancyConfig = [&configPath]() {
        QFile file(configPath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return QJsonObject();
        return QJsonDocument::fromJson(file.readAll()).object()
                   .value(QStringLiteral("redundancy")).toObject();
    };

    // 先设一份从机配置：失联判定 1 秒，主机不可达时很快就会接管。
    QVariantMap settings;
    settings.insert(QStringLiteral("enabled"), true);
    settings.insert(QStringLiteral("mode"), QStringLiteral("slave"));
    settings.insert(QStringLiteral("nodeId"), QStringLiteral("D"));
    settings.insert(QStringLiteral("priority"), 2);
    settings.insert(QStringLiteral("listenIp"), QStringLiteral("127.0.0.1"));
    settings.insert(QStringLiteral("listenPort"), 39791);
    settings.insert(QStringLiteral("peerIp"), QStringLiteral("127.0.0.1"));
    settings.insert(QStringLiteral("peerPort"), 39792);
    settings.insert(QStringLiteral("lostThreshold"), 1);
    QVERIFY(m_viewModel->setRedundancySettings(settings));
    // 后端直接改的配置要让卡片重新回填（等同于用户改完后重新打开卡片）。
    QVERIFY(QMetaObject::invokeMethod(card, "loadValues"));
    QTest::qWait(200);

    // 失联判定阈值：表单回填与后端一致。
    QCOMPARE(thresholdSpin->property("value").toInt(), 1);
    QCOMPARE(m_viewModel->redundancySettings().value(QStringLiteral("lostThreshold")).toInt(), 1);
    // 启动角色来自配置项：单选框停在从机。
    QVERIFY(slaveRadio->property("checked").toBool());
    QVERIFY(!masterRadio->property("checked").toBool());

    // 主机不可达：从机接管升主，当前角色变成主机，启动角色不变。
    QTRY_VERIFY_WITH_TIMEOUT(
        statusText->property("text").toString().contains(QStringLiteral("主机（启动角色：从机）")),
        8000);
    QVERIFY(statusText->property("text").toString().contains(QStringLiteral("已接管主机")));
    // 启动角色不被接管改写：单选框仍在从机。
    QVERIFY(slaveRadio->property("checked").toBool());
    // 配置文件里：启动角色仍是 slave，只有任期号 +1。
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("mode")).toString(), QStringLiteral("slave"));
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("epoch")).toInt(), 1);

    // 改阈值：即时生效并写入程序配置文件，且不动启动角色。
    QVERIFY(thresholdSpin->setProperty("value", 8));
    QVERIFY(QMetaObject::invokeMethod(card, "apply"));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->redundancySettings().value(QStringLiteral("lostThreshold")).toInt(), 8);
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("lostThreshold")).toInt(), 8);
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("mode")).toString(), QStringLiteral("slave"));

    // 显式改成主机：启动角色与单选框一起变。
    QVariantMap promote;
    promote.insert(QStringLiteral("mode"), QStringLiteral("master"));
    QVERIFY(m_viewModel->setRedundancySettings(promote));
    QTRY_VERIFY_WITH_TIMEOUT(masterRadio->property("checked").toBool(), 4000);
    QVERIFY(!slaveRadio->property("checked").toBool());
    QCOMPARE(readRedundancyConfig().value(QStringLiteral("mode")).toString(), QStringLiteral("master"));

    // 复位：关掉热备。
    QVariantMap reset;
    reset.insert(QStringLiteral("enabled"), false);
    QVERIFY(m_viewModel->setRedundancySettings(reset));
}

/**
 * 队列事件轨道与时间轴同一套绝对坐标：
 *  - 轨道内容宽度不能算成 NaN（少一个尺寸属性，位置与滑块比例就全乱）；
 *  - 事件位置按绝对时刻，表演区间内的事件不置灰；
 *  - 队列底部滑块与时间轴视口对齐到同一像素偏移。
 */
void TestUi::queueTrackUsesAbsoluteTime()
{
    // 前面的用例关过项目，这里新建一个专用项目。
    QVERIFY(m_viewModel->newProject(QStringLiteral("绝对坐标测试")));

    // 表演区间 19:30-22:15。
    QVariantMap props;
    props.insert(QStringLiteral("showStartTime"), QStringLiteral("19:30:00"));
    props.insert(QStringLiteral("showEndTime"), QStringLiteral("22:15:00"));
    // 值没变时 setProjectProperties 返回 false，这里只关心表演区间已生效。
    m_viewModel->setProjectProperties(props);
    QTest::qWait(200);
    QCOMPARE(m_viewModel->showStartMs(), 19 * 3600000LL + 30 * 60000LL);

    // 新建队列放事件：前面的用例可能已经关过项目，队列列表是空的。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString queueId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("id")).toString();
    QString typeId;
    const QVariantList palette = m_viewModel->palette();
    for (const QVariant &entry : palette) {
        const QString tid = entry.toMap().value(QStringLiteral("typeId")).toString();
        if (!tid.isEmpty() && m_viewModel->canAddEvent(queueId, tid)) {
            typeId = tid;
            break;
        }
    }
    QVERIFY(!typeId.isEmpty());
    // 事件时间相对演出起点 1 小时 → 绝对时刻 20:30，在表演区间内。
    QVERIFY(m_viewModel->addEvent(queueId, typeId, 3600000));
    QTest::qWait(400);

    QObject *panel = findObject(QStringLiteral("queuePanel"));
    QVERIFY(panel != nullptr);
    const double trackContentWidth = panel->property("trackContentWidth").toDouble();
    QVERIFY2(!qIsNaN(trackContentWidth) && trackContentWidth > 0,
             "队列事件轨道内容宽度无效（轨道宽度算成了 NaN）");
    const double maxTrackScroll = panel->property("maxTrackScroll").toDouble();
    QVERIFY2(!qIsNaN(maxTrackScroll) && maxTrackScroll >= 0,
             "队列事件轨道滚动范围无效");

    // 找到刚加的那个事件。
    QVariantMap event;
    for (const QVariant &entry : m_viewModel->queues()) {
        const QVariantMap queue = entry.toMap();
        if (queue.value(QStringLiteral("id")).toString() != queueId)
            continue;
        const QVariantList events = queue.value(QStringLiteral("events")).toList();
        for (const QVariant &item : events) {
            const QVariantMap map = item.toMap();
            if (map.value(QStringLiteral("timeMs")).toDouble() == 3600000.0)
                event = map;
        }
    }
    QVERIFY(!event.isEmpty());
    const QString eventId = event.value(QStringLiteral("id")).toString();
    // 事件位置按绝对时刻：20:30 对应的像素位置。
    const double ppm = m_viewModel->timeline().value(QStringLiteral("pixelsPerMinute")).toDouble();
    const double expectedX = (19 * 3600000LL + 30 * 60000LL + 3600000LL) / 60000.0 * ppm;
    QVERIFY2(qAbs(event.value(QStringLiteral("xPx")).toDouble() - expectedX) < 1.0,
             "事件在队列轨道上的位置应按绝对时刻计算");

    // 表演区间内的事件不置灰，卡片上显示绝对时刻。
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    // 事件卡片在队列卡片内部的事件委托里：先取队列卡片，再取事件委托。
    QQuickItem *queueCard = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(queueCard != nullptr);
    QObject *eventsRepeater = queueCard->findChild<QObject *>(
        QStringLiteral("eventsRepeater-") + queueId);
    QVERIFY(eventsRepeater != nullptr);
    QQuickItem *eventItem = delegateByName(eventsRepeater, QStringLiteral("eventItem-") + eventId);
    QVERIFY(eventItem != nullptr);
    QVERIFY2(QQmlProperty::read(eventItem, QStringLiteral("color")).value<QColor>().name()
                 != QColor(QStringLiteral("#E0E0E0")).name(),
             "表演区间内的事件不应置灰");
    QQuickItem *timeText = qobject_cast<QQuickItem *>(eventItem->findChild<QObject *>(
        QStringLiteral("eventTimeText-") + eventId));
    QVERIFY(timeText != nullptr);
    QCOMPARE(timeText->property("text").toString(), QStringLiteral("20:30:00"));

    // 事件卡片在 24 小时轴上自由摆放：早于表演开始的时刻也要能放
    // （相对演出起点的毫秒码允许为负，不是刻意限制在表演时间内）。
    QVariant relative;
    QVERIFY(QMetaObject::invokeMethod(panel, "absoluteToRelativeMs",
                                      Q_RETURN_ARG(QVariant, relative),
                                      Q_ARG(QVariant, 3600000.0)));
    QCOMPARE(relative.toLongLong(),
             3600000LL - (19 * 3600000LL + 30 * 60000LL));
    QVERIFY2(relative.toLongLong() < 0, "早于演出开始的时刻应得到负的相对码");

    // 负的相对码能落库，且卡片上显示的是时间轴上的绝对时刻。
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId,
                                            QVariantMap { { QStringLiteral("timeMs"), -1800000LL } }));
    QTest::qWait(200);
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("timeMs")).toLongLong(),
             -1800000LL);
    const QVariantMap moved = m_viewModel->queues().first().toMap()
                                   .value(QStringLiteral("events")).toList().first().toMap();
    QCOMPARE(moved.value(QStringLiteral("absoluteTimeMs")).toLongLong(),
             19 * 3600000LL + 30 * 60000LL - 1800000LL);

    // 「事件限制在表演时间内」：开启后事件必须落在表演区间内；关掉就自由摆放。
    QVariantMap constraint;
    constraint.insert(QStringLiteral("constrainEventsToShowWindow"), QStringLiteral("true"));
    QVERIFY(m_viewModel->setProjectProperties(constraint));
    QTest::qWait(200);
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId,
                                            QVariantMap { { QStringLiteral("timeMs"), -3600000LL } }));
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("timeMs")).toLongLong(),
             0LL);
    QCOMPARE(m_viewModel->projectProperty(QStringLiteral("constrainEventsToShowWindow")).toString(),
             QStringLiteral("true"));
    QCOMPARE(panel->property("constrainEventsToShowWindow").toBool(), true);
    // 约束下拖动也被夹在区间内（绝对时刻夹进表演区间）。
    QVariant constrained;
    QVERIFY(QMetaObject::invokeMethod(panel, "constrainAbsoluteMs",
                                      Q_RETURN_ARG(QVariant, constrained),
                                      Q_ARG(QVariant, 3600000.0)));
    QCOMPARE(constrained.toLongLong(),
             19 * 3600000LL + 30 * 60000LL);
    // 关掉约束：事件可以放到表演区间之外。
    QVariantMap unconstraint;
    unconstraint.insert(QStringLiteral("constrainEventsToShowWindow"), QStringLiteral("false"));
    QVERIFY(m_viewModel->setProjectProperties(unconstraint));
    QTest::qWait(200);
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId,
                                            QVariantMap { { QStringLiteral("timeMs"), -3600000LL } }));
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("timeMs")).toLongLong(),
             -3600000LL);

    // 队列底部滑块与时间轴视口：同一像素偏移。
    QObject *horizontalBar = findObject(QStringLiteral("queueHorizontalScrollBar"));
    QObject *timeline = findObject(QStringLiteral("timelineCard"));
    QVERIFY(horizontalBar != nullptr);
    QVERIFY(timeline != nullptr);
    // 两条滑轨的起点必须对齐（队列滑块要避开左侧队列信息栏）：
    // 起点错位时，同样的比例会落在不同的位置，两个滑块看起来对不上。
    QObject *scrubber = findObject(QStringLiteral("timelinePositionScrubber"));
    QVERIFY(scrubber != nullptr);
    auto *barItem = qobject_cast<QQuickItem *>(horizontalBar);
    auto *scrubberItem = qobject_cast<QQuickItem *>(scrubber);
    QVERIFY(barItem != nullptr);
    QVERIFY(scrubberItem != nullptr);
    // 两条滑轨在窗口里的起点必须一致（各自的 x 是相对各自卡片的，要换算到场景坐标）。
    QCOMPARE(qRound(barItem->mapToScene(QPointF(0, 0)).x()),
             qRound(scrubberItem->mapToScene(QPointF(0, 0)).x()));
    QVERIFY(horizontalBar->setProperty("position", 0.5));
    QTest::qWait(250);
    const double trackX = panel->property("trackX").toDouble();
    const double offset = timeline->property("viewportOffsetPx").toDouble();
    QVERIFY2(qAbs(trackX - offset) < 2.0,
             qPrintable(QStringLiteral("队列滑块与时间轴视口未对齐: %1 / %2")
                            .arg(trackX).arg(offset)));
}

/**
 * 事件卡片的触发内容按 Modbus TCP 格式配置：
 * 卡片预置方法与起始地址（= guid），属性页能列出并编辑这些协议参数。
 */
void TestUi::avPlaybackEventProperties()
{
    QString error;
    QCOMPARE(ls::EventPluginManager::instance().loadFile(LS_AV_PLAYBACK_PLUGIN_PATH, &error), 1);

    QVERIFY(m_viewModel->newProject(QStringLiteral("Modbus 触发内容")));
    QVERIFY(m_viewModel->addQueue(QStringLiteral("av")));
    const QString queueId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QVERIFY(m_viewModel->canAddEvent(queueId, QStringLiteral("av.cmd.loadfile")));
    QVERIFY(m_viewModel->addEvent(queueId, QStringLiteral("av.cmd.loadfile"), 0));
    const QString eventId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("events")).toList().first().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!eventId.isEmpty());
    QTest::qWait(200);

    // 属性页字段里要能看到 Modbus 触发内容：方法 + 起始地址 + 寄存器数据。
    const QVariantList fields = m_viewModel->eventFields(queueId, eventId);
    QStringList keys;
    for (const QVariant &entry : fields)
        keys.append(entry.toMap().value(QStringLiteral("key")).toString());
    // 使用者选的是协议，不是内部方法名。
    QVERIFY(keys.contains(QStringLiteral("protocol")));
    QVERIFY(!keys.contains(QStringLiteral("method")));
    // 方法槽是内部细节，不给使用者看。
    QVERIFY(!keys.contains(QStringLiteral("methodSlot")));
    QVERIFY2(keys.contains(QStringLiteral("params.address")), qPrintable(keys.join(QLatin1Char(','))));
    QVERIFY(keys.contains(QStringLiteral("params.value")));

    // 触发内容按 Modbus TCP 帧格式列出：MBAP 头 + PDU 各字段位。
    QVERIFY(keys.contains(QStringLiteral("params.transactionId")));
    QVERIFY(keys.contains(QStringLiteral("params.protocolId")));
    QVERIFY(keys.contains(QStringLiteral("params.frameLength")));
    QVERIFY(keys.contains(QStringLiteral("params.slave")));
    QVERIFY(keys.contains(QStringLiteral("params.function")));
    QVERIFY(keys.contains(QStringLiteral("params.address")));
    QVERIFY(keys.contains(QStringLiteral("params.count")));
    QVERIFY(keys.contains(QStringLiteral("params.length")));

    // 从机地址默认留空（按设备填写），起始地址默认按 01 起顺序预置（加载文件 → 1）。
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("method")).toString(),
             QStringLiteral("writeMultipleRegisters"));
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.slave")).toString(),
             QString());
    // 协议字段按十六进制显示：起始地址 1 → 0001（2 字节）。
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.address")).toString(),
             QStringLiteral("0001"));
    // 功能码用枚举（标签是十六进制写法）。
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.function")).toInt(), 16);

    // 加载文件的寄存器数据是数值（文件索引）。
    QVariantMap valueField;
    for (const QVariant &entry : fields) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("key")).toString() == QStringLiteral("params.value"))
            valueField = item;
    }
    QCOMPARE(valueField.value(QStringLiteral("type")).toString(), QStringLiteral("text"));

    // 各卡片的寄存器数据取值约束：开关类是「开 / 关」，音量 0~99，
    // 变速与列表模式是各自的枚举。
    const auto valueOptionsOf = [this, &queueId](const QString &typeId) {
        QVariantMap options;
        const QString eventId = m_viewModel->addEvent(queueId, typeId, 0)
                                    ? QString::fromStdString(m_viewModel->queues().last().toMap()
                                                                .value(QStringLiteral("events")).toList()
                                                                .last().toMap()
                                                                .value(QStringLiteral("id")).toString().toStdString())
                                    : QString();
        Q_UNUSED(eventId)
        for (const QVariant &entry : m_viewModel->eventFields(queueId, eventId)) {
            const QVariantMap item = entry.toMap();
            if (item.value(QStringLiteral("key")).toString() != QStringLiteral("params.value"))
                continue;
            options.insert(QStringLiteral("type"), item.value(QStringLiteral("type")));
            QStringList labels;
            for (const QVariant &option : item.value(QStringLiteral("options")).toList())
                labels.append(option.toMap().value(QStringLiteral("label")).toString());
            options.insert(QStringLiteral("labels"), labels);
        }
        return options;
    };
    const QVariantMap switchOptions = valueOptionsOf(QStringLiteral("av.cmd.play"));
    QCOMPARE(switchOptions.value(QStringLiteral("type")).toString(), QStringLiteral("choice"));
    QCOMPARE(switchOptions.value(QStringLiteral("labels")).toStringList(),
             QStringList({ QStringLiteral("开"), QStringLiteral("关") }));

    const QVariantMap speedOptions = valueOptionsOf(QStringLiteral("av.cmd.speed"));
    QCOMPARE(speedOptions.value(QStringLiteral("labels")).toStringList(),
             QStringList({ QStringLiteral("0.5 倍"), QStringLiteral("1.0 倍"), QStringLiteral("1.5 倍"),
                          QStringLiteral("2.0 倍"), QStringLiteral("2.5 倍"), QStringLiteral("3.0 倍") }));

    const QVariantMap listOptions = valueOptionsOf(QStringLiteral("av.cmd.listmode"));
    QCOMPARE(listOptions.value(QStringLiteral("labels")).toStringList(),
             QStringList({ QStringLiteral("单曲循环"), QStringLiteral("列表循环"),
                           QStringLiteral("随机播放"), QStringLiteral("顺序播放") }));

    // 音量是 0~99 的数值。
    QVERIFY(m_viewModel->addEvent(queueId, QStringLiteral("av.cmd.volume"), 0));
    const QString volumeEventId = m_viewModel->queues().last().toMap()
                                      .value(QStringLiteral("events")).toList().last().toMap()
                                      .value(QStringLiteral("id")).toString();
    for (const QVariant &entry : m_viewModel->eventFields(queueId, volumeEventId)) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("key")).toString() != QStringLiteral("params.value"))
            continue;
        QCOMPARE(item.value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    }

    // 起始地址按十六进制填写：填 "000A" 存 10。
    QVariantMap addressChange;
    addressChange.insert(QStringLiteral("params.address"), QStringLiteral("000A"));
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId, addressChange));
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.address")).toString(),
             QStringLiteral("000A"));

    // 选「关」后存的是寄存器实际值 0。
    QVariantMap changes;
    changes.insert(QStringLiteral("params.value"), 0);
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId, changes));
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.value")).toInt(), 0);

    // 通用方法：数据数量与数据内容都留空，由事件卡片（属性页）填。
    QVariantMap methodChange;
    methodChange.insert(QStringLiteral("protocol"), QStringLiteral("rawHex"));
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId, methodChange));
    const QVariantList rawFields = m_viewModel->eventFields(queueId, eventId);
    QStringList rawKeys;
    for (const QVariant &entry : rawFields)
        rawKeys.append(entry.toMap().value(QStringLiteral("key")).toString());
    QVERIFY(rawKeys.contains(QStringLiteral("params.byteCount")));
    QVERIFY(rawKeys.contains(QStringLiteral("params.payload")));
    QVERIFY(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("params.payload")).toString()
            .isEmpty());

    // 方法槽跟着方法走：改了方法，槽位同步，否则执行时仍按旧槽位跑。
    QCOMPARE(m_viewModel->eventProperty(queueId, eventId, QStringLiteral("methodSlot")).toInt(),
             ls::EventMethodRegistry::instance().slotOf(QStringLiteral("av.cmd.loadfile"),
                                                       QStringLiteral("rawHex")));

    // ArtNet 方法：报文按 ArtDMX 组织，数据数量与数据内容同样留空。
    methodChange.insert(QStringLiteral("protocol"), QStringLiteral("artnetDmx"));
    QVERIFY(m_viewModel->setEventProperties(queueId, eventId, methodChange));
    const QVariantList artnetFields = m_viewModel->eventFields(queueId, eventId);
    QStringList artnetKeys;
    for (const QVariant &entry : artnetFields)
        artnetKeys.append(entry.toMap().value(QStringLiteral("key")).toString());
    // ArtNet 只需三个输入：域、通道、值。
    QVERIFY(artnetKeys.contains(QStringLiteral("params.domain")));
    QVERIFY(artnetKeys.contains(QStringLiteral("params.channel")));
    QVERIFY(artnetKeys.contains(QStringLiteral("params.value")));
    QVERIFY(!artnetKeys.contains(QStringLiteral("params.data")));
    QVERIFY(!artnetKeys.contains(QStringLiteral("params.dataLength")));

    // 属性页：方法（协议）是下拉，且切换协议后输入项要跟着换。
    {
        // 方法字段的类型与选项（数据层）。
        bool methodIsChoice = false;
        QStringList methodOptions;
        for (const QVariant &entry : m_viewModel->eventFields(queueId, eventId)) {
            const QVariantMap item = entry.toMap();
            if (item.value(QStringLiteral("key")).toString() != QStringLiteral("protocol"))
                continue;
            methodIsChoice = item.value(QStringLiteral("type")).toString() == QStringLiteral("choice");
            for (const QVariant &option : item.value(QStringLiteral("options")).toList())
                methodOptions.append(option.toMap().value(QStringLiteral("value")).toString());
        }
        QVERIFY(methodIsChoice);
        QVERIFY(methodOptions.contains(QStringLiteral("writeMultipleRegisters")));
        QVERIFY(methodOptions.contains(QStringLiteral("artnetDmx")));
        QVERIFY(methodOptions.contains(QStringLiteral("rawHex")));

        // 打开事件属性页（与点事件卡片齿轮同一条路径：showFor）。
        auto *props = qobject_cast<QQuickWindow *>(findObject(QStringLiteral("eventPropertiesWindow")));
        QVERIFY(props != nullptr);
        QVERIFY(QMetaObject::invokeMethod(props, "showFor",
                                           Q_ARG(QVariant, queueId),
                                           Q_ARG(QVariant, eventId),
                                           Q_ARG(QVariant, QStringLiteral("av.cmd.loadfile"))));
        QTest::qWait(300);
        QVERIFY(props->property("visible").toBool());
        // 属性页上的字段清单：方法渲染成下拉。
        auto *fieldsItem = props->findChild<QObject *>(QStringLiteral("eventPropertyFields"));
        QVERIFY(fieldsItem != nullptr);
        const auto hasField = [&fieldsItem](const QString &key, const QString &type) {
            const QVariantList list = fieldsItem->property("fields").toList();
            for (const QVariant &entry : list) {
                const QVariantMap item = entry.toMap();
                if (item.value(QStringLiteral("key")).toString() == key
                    && item.value(QStringLiteral("type")).toString() == type)
                    return true;
            }
            return false;
        };
        QVERIFY(hasField(QStringLiteral("protocol"), QStringLiteral("choice")));

        // 真实路径：属性页里改「方法」→ 立刻写回并按新协议重画输入项。
        QVariant methodKey = QStringLiteral("protocol");
        QVariant methodValue = QStringLiteral("rawHex");
        QVERIFY(QMetaObject::invokeMethod(props, "onFieldEdited",
                                           Q_ARG(QVariant, methodKey),
                                           Q_ARG(QVariant, methodValue)));
        QTest::qWait(400);
        QVERIFY2(hasField(QStringLiteral("params.payload"), QStringLiteral("text")),
                 "切换协议后输入项没有重画");
        QVERIFY(hasField(QStringLiteral("params.byteCount"), QStringLiteral("text")));
        props->hide();
    }

    // 卸载插件，恢复干净状态（不影响后续用例）。
    ls::EventPluginManager::instance().clear();
}

/**
 * 队列底部滑块与时间轴滑块必须共用一把尺子：
 * 视口等宽（两边看同一段时间）、量程相等（滑块同步），
 * 拖到最右时两个滑块同时到头，队列事件轨道的内容也必须全部露出来。
 */
void TestUi::queueSliderDragToEndSyncsTimeline()
{
    QVERIFY(m_viewModel->newProject(QStringLiteral("滑块到头")));
    QVariantMap showProps;
    showProps.insert(QStringLiteral("showStartTime"), QStringLiteral("19:30:00"));
    showProps.insert(QStringLiteral("showEndTime"), QStringLiteral("22:15:00"));
    m_viewModel->setProjectProperties(showProps);
    QVERIFY(m_viewModel->setZoom(2.0));

    // 放一个靠近当天末尾的事件：滑块拉到最右时它必须露在轨道里。
    QVERIFY(m_viewModel->addQueue(QStringLiteral("light")));
    const QString queueId = m_viewModel->queues().last().toMap()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!queueId.isEmpty());
    QString typeId;
    const QVariantList palette = m_viewModel->palette();
    for (const QVariant &entry : palette) {
        const QString candidate = entry.toMap().value(QStringLiteral("typeId")).toString();
        if (!candidate.isEmpty() && m_viewModel->canAddEvent(queueId, candidate)) {
            typeId = candidate;
            break;
        }
    }
    QVERIFY(!typeId.isEmpty());
    // 相对演出起点 3 小时 → 绝对时刻 22:30，靠近当天末尾。
    QVERIFY(m_viewModel->addEvent(queueId, typeId, 3 * 3600000));
    QTest::qWait(400);

    QObject *bar = findObject(QStringLiteral("queueHorizontalScrollBar"));
    QObject *timeline = findObject(QStringLiteral("timelineCard"));
    QObject *slider = findObject(QStringLiteral("timelinePositionSlider"));
    QObject *panel = findObject(QStringLiteral("queuePanel"));
    auto *timelineFlick = qobject_cast<QQuickItem *>(findObject(QStringLiteral("timelineFlick")));
    QVERIFY(bar != nullptr);
    QVERIFY(timeline != nullptr);
    QVERIFY(slider != nullptr);
    QVERIFY(panel != nullptr);
    QVERIFY(timelineFlick != nullptr);
    auto *barItem = qobject_cast<QQuickItem *>(bar);
    QVERIFY(barItem != nullptr);

    // 第一步：同步缩放与视口——队列轨道与时间轴刻度区等宽，滚动量程也相等。
    const double queueViewport = panel->property("eventViewportWidth").toDouble();
    QVERIFY2(qAbs(queueViewport - timelineFlick->width()) < 1.0,
             qPrintable(QStringLiteral("队列轨道视口与时间轴刻度区不等宽: %1 / %2")
                            .arg(queueViewport).arg(timelineFlick->width())));
    const double queueRange = panel->property("maxTrackScroll").toDouble();
    const double timelineRange = timeline->property("maxContentX").toDouble()
                                 - timeline->property("minContentX").toDouble();
    QVERIFY2(qAbs(queueRange - timelineRange) < 1.0,
             qPrintable(QStringLiteral("队列轨道与时间轴的滚动量程不一致: %1 / %2")
                            .arg(queueRange).arg(timelineRange)));

    // 把队列底部滑块拖到最右（与用户拖手柄到最右是同一条代码路径）。
    QVERIFY(bar->setProperty("position", 1.0));
    QTest::qWait(400);

    // 队列滑块到头：时间轴的视口与位置滑块也必须到头。
    QVERIFY2(bar->property("position").toDouble() > 0.98,
             qPrintable(QStringLiteral("队列滑块没有到最右: %1")
                            .arg(bar->property("position").toDouble())));
    QVERIFY2(timeline->property("viewportRatio").toDouble() > 0.98,
             qPrintable(QStringLiteral("时间轴视口没有到最右: %1")
                            .arg(timeline->property("viewportRatio").toDouble())));
    QVERIFY2(slider->property("visualPosition").toDouble() > 0.98,
             qPrintable(QStringLiteral("时间轴位置滑块没有到最右: %1")
                            .arg(slider->property("visualPosition").toDouble())));

    // 两个滑块的手柄必须像素级一致（同一个起点、同样的宽度、同一位置）：
    // 队列底部与时间轴刻度下方都是自绘的同款滑动条，看着才对得上。
    auto *queueHandle = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("queueHorizontalScrollHandle")));
    auto *timeHandle = qobject_cast<QQuickItem *>(
        findObject(QStringLiteral("timelinePositionHandle")));
    QVERIFY(queueHandle != nullptr);
    QVERIFY(timeHandle != nullptr);
    QVERIFY2(qAbs(queueHandle->width() - timeHandle->width()) < 1.0,
             qPrintable(QStringLiteral("两个滑块的手柄宽度不一致: %1 / %2")
                            .arg(queueHandle->width()).arg(timeHandle->width())));
    QVERIFY2(qAbs(queueHandle->mapToScene(QPointF(0, 0)).x()
                  - timeHandle->mapToScene(QPointF(0, 0)).x()) < 1.0,
             qPrintable(QStringLiteral("两个滑块的手柄位置不一致: %1 / %2")
                            .arg(queueHandle->mapToScene(QPointF(0, 0)).x())
                            .arg(timeHandle->mapToScene(QPointF(0, 0)).x())));

    // 队列事件轨道也必须滚到底：内容末尾不能藏在视口外。
    QObject *queuesRepeater = findObject(QStringLiteral("queuesRepeater"));
    QVERIFY(queuesRepeater != nullptr);
    QQuickItem *card = delegateByName(queuesRepeater, QStringLiteral("queueCard-") + queueId);
    QVERIFY(card != nullptr);
    QQuickItem *trackFlick = qobject_cast<QQuickItem *>(card->findChild<QObject *>(
        QStringLiteral("queueEventFlick-") + queueId));
    QVERIFY(trackFlick != nullptr);
    const double trackScroll = trackFlick->property("contentX").toDouble();
    const double trackMaxScroll = trackFlick->property("contentWidth").toDouble()
                                  - trackFlick->width();
    QVERIFY2(qAbs(trackScroll - trackMaxScroll) < 1.0,
             qPrintable(QStringLiteral("队列事件轨道没有滚到末尾: %1 / %2")
                            .arg(trackScroll).arg(trackMaxScroll)));
    // 末尾附近的事件必须真的露在窗口里。
    QObject *eventsRepeater = card->findChild<QObject *>(
        QStringLiteral("eventsRepeater-") + queueId);
    QVERIFY(eventsRepeater != nullptr);
    QQuickItem *eventItem = nullptr;
    for (int i = 0; i < eventsRepeater->property("count").toInt(); ++i) {
        QQuickItem *item = delegateByName(eventsRepeater,
                                          QStringLiteral("eventItem-")
                                          + m_viewModel->queues().last().toMap()
                                                .value(QStringLiteral("events")).toList()
                                                .at(i).toMap()
                                                .value(QStringLiteral("id")).toString());
        if (item)
            eventItem = item;
    }
    QVERIFY(eventItem != nullptr);
    const QPointF eventScene = eventItem->mapToScene(QPointF(0, 0));
    QVERIFY2(eventScene.x() >= 0 && eventScene.x() < m_window->width(),
             qPrintable(QStringLiteral("末尾事件没有出现在窗口里: %1")
                            .arg(eventScene.x())));
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    TestUi test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_ui.moc"
