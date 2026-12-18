#include "UiViewModel.h"

#include "lightshow/ComponentPlugin.h"
#include "lightshow/PointTablePlugin.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQmlContext>
#include <QQmlError>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#ifndef LS_QML_DIR
#define LS_QML_DIR ""
#endif

namespace {

bool loadPluginFile(const QString &path, QString *error)
{
    const bool isDir = QFileInfo(path).isDir();
    if (isDir) {
        const int pointCount = ls::PointTablePluginManager::instance().loadDirectory(path, error);
        const int eventCount = ls::EventPluginManager::instance().loadDirectory(path, error);
        const int queueCount = ls::QueuePluginManager::instance().loadDirectory(path, error);
        return pointCount + eventCount + queueCount > 0;
    }
    QString pointError;
    QString eventError;
    QString queueError;
    const bool loaded = ls::PointTablePluginManager::instance().loadById(path, &pointError)
                     || ls::EventPluginManager::instance().loadById(path, &eventError)
                     || ls::QueuePluginManager::instance().loadById(path, &queueError);
    if (!loaded && error)
        *error = !pointError.isEmpty() ? pointError : (!eventError.isEmpty() ? eventError : queueError);
    return loaded;
}

} // namespace

int main(int argc, char *argv[])
{
    // QGuiApplication 会把 --plugin 当作 Qt 自身选项移除，先保留原始参数供业务解析。
    QStringList rawArguments;
    for (int i = 0; i < argc; ++i)
        rawArguments.append(QString::fromLocal8Bit(argv[i]));

    QGuiApplication app(argc, argv);
    QGuiApplication::setFont(QFont(QStringLiteral("Microsoft YaHei"), 9));
    QCoreApplication::setApplicationName(QStringLiteral("lightshow-ui"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("LightShowServer QML 演出编辑器"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({{QStringLiteral("p"), QStringLiteral("project")},
                      QStringLiteral("启动时打开项目"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("plugin"),
                      QStringLiteral("预加载点表/事件/队列插件"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("event-plugin"),
                      QStringLiteral("预加载事件插件"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("queue-plugin"),
                      QStringLiteral("预加载队列插件"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("smoke-ms"),
                      QStringLiteral("自动退出延时（冒烟测试用，毫秒）"), QStringLiteral("ms")});
    parser.addOption({QStringLiteral("screenshot"),
                      QStringLiteral("截取主窗口并退出（冒烟测试用）"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("screenshot-window"),
                      QStringLiteral("截取指定 objectName 的窗口并退出"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("open-gateway-config"),
                      QStringLiteral("启动后打开网关配置子窗口（调试用）")});
    parser.addOption({QStringLiteral("open-queue-properties"),
                      QStringLiteral("启动后打开队列属性子窗口（调试用）")});
    parser.addOption({QStringLiteral("open-project-properties"),
                      QStringLiteral("启动后打开项目属性子窗口（调试用）")});
    parser.addOption({QStringLiteral("open-new-project"),
                      QStringLiteral("启动后打开新建项目子窗口（调试用）")});
    parser.process(rawArguments);

    QTextStream out(stdout);
    for (const QString &path : parser.values(QStringLiteral("plugin"))) {
        QString error;
        if (!loadPluginFile(path, &error)) {
            out << QStringLiteral("插件加载失败: %1\n").arg(error);
            return 3;
        }
    }
    for (const QString &path : parser.values(QStringLiteral("event-plugin"))) {
        QString error;
        const bool isDir = QFileInfo(path).isDir();
        const bool loaded = isDir
                          ? ls::EventPluginManager::instance().loadDirectory(path, &error) > 0
                          : ls::EventPluginManager::instance().loadById(path, &error);
        if (!loaded) {
            out << QStringLiteral("事件插件加载失败: %1\n").arg(error);
            return 3;
        }
    }
    for (const QString &path : parser.values(QStringLiteral("queue-plugin"))) {
        QString error;
        const bool isDir = QFileInfo(path).isDir();
        const bool loaded = isDir
                          ? ls::QueuePluginManager::instance().loadDirectory(path, &error) > 0
                          : ls::QueuePluginManager::instance().loadById(path, &error);
        if (!loaded) {
            out << QStringLiteral("队列插件加载失败: %1\n").arg(error);
            return 3;
        }
    }

    // 自动加载程序目录下的事件插件：事件卡片库里的卡片随程序启动即可用，
    // 不用再手动带 --plugin 参数（没带参数时插件不加载，卡片就看不见）。
    // 必须在视图模型构造之前加载：调色板是在视图模型构造时按当前类型注册表生成的。
    {
        const QString pluginDir = QCoreApplication::applicationDirPath() + QStringLiteral("/plugins");
        QString pluginError;
        ls::EventPluginManager::instance().loadDirectory(pluginDir, &pluginError);
    }

    UiViewModel viewModel;
    if (parser.isSet(QStringLiteral("project"))) {
        QString error;
        if (!viewModel.openProject(parser.value(QStringLiteral("project")))) {
            out << QStringLiteral("项目加载失败: %1\n").arg(viewModel.lastError());
            return 1;
        }
    }

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlEngine::warnings, &engine,
                     [&out](const QList<QQmlError> &errors) {
                         for (const QQmlError &error : errors)
                             out << QStringLiteral("QML: %1\n").arg(error.toString());
                         out.flush();
                     });
    engine.rootContext()->setContextProperty(QStringLiteral("vm"), &viewModel);

    // 部署后优先使用 bin/qml；源码树直接运行时回退到编译期记录的路径。
    QString qmlDir = QCoreApplication::applicationDirPath() + QStringLiteral("/qml");
    if (!QFileInfo(qmlDir + QStringLiteral("/main.qml")).isFile())
        qmlDir = QStringLiteral(LS_QML_DIR);
    const QUrl qmlUrl = QUrl::fromLocalFile(qmlDir + QStringLiteral("/main.qml"));
    engine.load(qmlUrl);
    if (engine.rootObjects().isEmpty()) {
        out << QStringLiteral("QML 界面加载失败: %1\n").arg(qmlUrl.toString());
        return 4;
    }
    const bool grabMain = parser.isSet(QStringLiteral("screenshot"));
    const bool grabNamed = parser.isSet(QStringLiteral("screenshot-window"));
    if (parser.isSet(QStringLiteral("open-gateway-config"))) {
        // 调试用：启动后自动打开网关配置子窗口。
        QTimer::singleShot(200, &engine, [&engine]() {
            for (QObject *root : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(root);
                if (!window)
                    continue;
                for (auto *child : window->findChildren<QQuickWindow *>()) {
                    if (child->objectName() == QStringLiteral("gatewayConfigWindow")) {
                        QMetaObject::invokeMethod(child, "openDialog");
                        return;
                    }
                }
            }
        });
    }
    if (parser.isSet(QStringLiteral("open-queue-properties"))) {
        // 调试用：启动后自动打开队列属性子窗口。
        QTimer::singleShot(200, &engine, [&engine]() {
            for (QObject *root : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(root);
                if (!window)
                    continue;
                for (auto *child : window->findChildren<QQuickWindow *>()) {
                    if (child->objectName() == QStringLiteral("queuePropertiesWindow")) {
                        QMetaObject::invokeMethod(child, "openFirst");
                        return;
                    }
                }
            }
        });
    }
    if (parser.isSet(QStringLiteral("open-project-properties"))) {
        // 调试用：启动后自动打开项目属性子窗口（与点卡片「属性」按钮同一条路径）。
        QTimer::singleShot(200, &engine, [&engine]() {
            for (QObject *root : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(root);
                if (!window)
                    continue;
                for (auto *child : window->findChildren<QQuickWindow *>()) {
                    if (child->objectName() == QStringLiteral("projectPropertiesWindow")) {
                        QMetaObject::invokeMethod(child, "openForEdit");
                        return;
                    }
                }
            }
        });
    }
    if (parser.isSet(QStringLiteral("open-new-project"))) {
        // 调试用：启动后自动打开新建项目子窗口。
        QTimer::singleShot(200, &engine, [&engine]() {
            for (QObject *root : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(root);
                if (!window)
                    continue;
                for (auto *child : window->findChildren<QQuickWindow *>()) {
                    if (child->objectName() == QStringLiteral("newProjectWindow")) {
                        QMetaObject::invokeMethod(child, "openForNew");
                        return;
                    }
                }
            }
        });
    }
    if (grabMain || grabNamed) {
        const QString mainPath = parser.value(QStringLiteral("screenshot"));
        const QString windowName = parser.value(QStringLiteral("screenshot-window"));
        const QFileInfo mainInfo(mainPath.isEmpty() ? QStringLiteral("screenshot.png") : mainPath);
        const QString namedPath = QStringLiteral("%1/%2-%3.png")
                                      .arg(mainInfo.absolutePath(),
                                           mainInfo.completeBaseName(),
                                           windowName);
        QTimer::singleShot(400, &engine, [&engine, &app, &out, grabMain, grabNamed, mainPath,
                                            windowName, namedPath]() {
            QQuickWindow *mainWindow = nullptr;
            for (QObject *root : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(root);
                if (window && window->objectName() == QStringLiteral("mainWindow")) {
                    mainWindow = window;
                    break;
                }
                if (!mainWindow && window)
                    mainWindow = window;
            }
            if (grabMain && mainWindow)
                mainWindow->grabWindow().save(mainPath);
            if (grabNamed) {
                // 辅助窗口（如事件卡片弹窗）以主窗口为父对象，需要在对象树中查找。
                QQuickWindow *target = nullptr;
                if (mainWindow && mainWindow->objectName() == windowName)
                    target = mainWindow;
                for (QObject *root : engine.rootObjects()) {
                    if (target)
                        break;
                    auto *window = qobject_cast<QQuickWindow *>(root);
                    if (!window)
                        continue;
                    for (auto *child : window->findChildren<QQuickWindow *>()) {
                        if (child->objectName() == windowName) {
                            target = child;
                            break;
                        }
                    }
                }
                if (target) {
                    // 调试抓图：目标窗口默认隐藏（如事件卡片库），抓图前先显示。
                    if (!target->isVisible())
                        target->show();
                    const QImage image = target->grabWindow();
                    out << QStringLiteral("窗口 %1: visible=%2 size=%3x%4 image=%5x%6 saved=%7\n")
                               .arg(windowName)
                               .arg(target->isVisible())
                               .arg(target->width())
                               .arg(target->height())
                               .arg(image.width())
                               .arg(image.height())
                               .arg(image.save(namedPath));
                } else {
                    out << QStringLiteral("未找到窗口: %1\n").arg(windowName);
                }
            }
            app.quit();
        });
    }
    if (parser.isSet(QStringLiteral("smoke-ms"))) {
        const int delay = qBound(100, parser.value(QStringLiteral("smoke-ms")).toInt(), 60000);
        QTimer::singleShot(delay, &app, &QGuiApplication::quit);
    }
    // 关闭程序前自动保存当前项目：有改动也不丢。
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &viewModel,
                     [&viewModel]() { viewModel.autoSaveProject(); });
    return app.exec();
}
