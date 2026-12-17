#include "lightshow/Application.h"
#include "lightshow/ComponentPlugin.h"
#include "lightshow/ErrorCodes.h"
#include "lightshow/PointTablePlugin.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QTextStream>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("lightshow-server"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("LightShowServer 无窗体时间轴演出控制服务"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({{QStringLiteral("p"), QStringLiteral("project")},
                      QStringLiteral("项目配置文件路径"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("control"),
                      QStringLiteral("外部控制监听地址，如 tcp://0.0.0.0:19000"), QStringLiteral("url")});
    parser.addOption({QStringLiteral("start"), QStringLiteral("加载项目后立即开始时钟")});
    parser.addOption({QStringLiteral("plugin"),
                      QStringLiteral("预加载插件文件或目录，自动识别点表/事件/队列（可多次指定）"),
                      QStringLiteral("path")});
    parser.addOption({QStringLiteral("event-plugin"),
                      QStringLiteral("预加载事件插件文件或目录（可多次指定）"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("queue-plugin"),
                      QStringLiteral("预加载队列插件文件或目录（可多次指定）"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("log"), QStringLiteral("日志文件路径（可选）"), QStringLiteral("path")});
    parser.process(app);

    QTextStream out(stdout);
    auto &pointTablePlugins = ls::PointTablePluginManager::instance();
    auto &eventPlugins = ls::EventPluginManager::instance();
    auto &queuePlugins = ls::QueuePluginManager::instance();
    for (const QString &pluginArg : parser.values(QStringLiteral("plugin"))) {
        QString pointError;
        QString eventError;
        QString queueError;
        bool loaded = false;
        if (QFileInfo(pluginArg).isDir()) {
            const int pointCount = pointTablePlugins.loadDirectory(pluginArg, &pointError);
            const int eventCount = eventPlugins.loadDirectory(pluginArg, &eventError);
            const int queueCount = queuePlugins.loadDirectory(pluginArg, &queueError);
            loaded = pointCount + eventCount + queueCount > 0;
        } else {
            loaded = pointTablePlugins.loadById(pluginArg, &pointError)
                  || eventPlugins.loadById(pluginArg, &eventError)
                  || queuePlugins.loadById(pluginArg, &queueError);
        }
        if (!loaded) {
            const QString detail = !pointError.isEmpty() ? pointError
                                 : (!eventError.isEmpty() ? eventError : queueError);
            out << QStringLiteral("插件加载失败: %1\n").arg(detail);
            return 3;
        }
    }
    for (const QString &pluginArg : parser.values(QStringLiteral("event-plugin"))) {
        QString pluginError;
        const bool loaded = QFileInfo(pluginArg).isDir()
                          ? eventPlugins.loadDirectory(pluginArg, &pluginError) > 0
                          : eventPlugins.loadById(pluginArg, &pluginError);
        if (!loaded) {
            out << QStringLiteral("事件插件加载失败: %1\n").arg(pluginError);
            return 3;
        }
    }
    for (const QString &pluginArg : parser.values(QStringLiteral("queue-plugin"))) {
        QString pluginError;
        const bool loaded = QFileInfo(pluginArg).isDir()
                          ? queuePlugins.loadDirectory(pluginArg, &pluginError) > 0
                          : queuePlugins.loadById(pluginArg, &pluginError);
        if (!loaded) {
            out << QStringLiteral("队列插件加载失败: %1\n").arg(pluginError);
            return 3;
        }
    }

    ls::ShowApplication show;

    QObject::connect(&show, &ls::ShowApplication::logMessage, &show,
                     [&out](int level, const QString &message) {
                         static const char *levels[] = {"D", "I", "W", "E", "F"};
                         const QString tag = level >= 0 && level < 5
                                           ? QString::fromLatin1(levels[level]) : QStringLiteral("I");
                         out << QStringLiteral("[%1] %2\n").arg(tag, message);
                         out.flush();
                     });

    if (parser.isSet(QStringLiteral("project"))) {
        QString error;
        if (!show.loadProject(parser.value(QStringLiteral("project")), &error)) {
            out << QStringLiteral("项目加载失败: %1\n").arg(error);
            return 1;
        }
        out << QStringLiteral("项目已加载: %1\n").arg(show.project()->meta.name);
    }

    if (parser.isSet(QStringLiteral("control"))) {
        QString error;
        if (!show.startControl(parser.value(QStringLiteral("control")), &error)) {
            out << QStringLiteral("外部控制启动失败: %1\n").arg(error);
            return 2;
        }
        out << QStringLiteral("外部控制已监听: %1\n")
               .arg(parser.value(QStringLiteral("control")));
    }

    if (parser.isSet(QStringLiteral("start")))
        show.startShow();

    out << QStringLiteral("lightshow-server 运行中，Ctrl+C 退出\n");
    out.flush();
    return app.exec();
}
