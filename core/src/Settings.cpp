#include "lightshow/Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace ls {
namespace {

const QString kSettingsFileName = QStringLiteral("show-settings.json");
/** 环境变量名：指定配置文件路径（测试隔离用，正常运行不设置）。 */
const char kSettingsPathEnv[] = "LIGHTSHOW_SETTINGS_FILE";

/** 目录可写判断：程序目录优先，现场改配置最方便。 */
bool directoryWritable(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir())
        return false;
    return QFileInfo(path).isWritable();
}

} // namespace

QString ShowSettings::defaultFilePath()
{
    // 显式指定路径（测试隔离用）：路径可直接指向文件。
    const QString overridden = qEnvironmentVariable(kSettingsPathEnv);
    if (!overridden.isEmpty())
        return QDir::fromNativeSeparators(overridden);

    const QString exeDir = QCoreApplication::applicationDirPath();
    if (directoryWritable(exeDir))
        return QDir(exeDir).absoluteFilePath(kSettingsFileName);

    // 程序目录不可写（例如装到了受保护目录）：退回用户配置目录。
    const QString fallback = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!fallback.isEmpty()) {
        QDir().mkpath(fallback);
        return QDir(fallback).absoluteFilePath(kSettingsFileName);
    }
    return QDir(exeDir).absoluteFilePath(kSettingsFileName);
}

ShowSettings ShowSettings::load(const QString &path, QString *error)
{
    ShowSettings settings;
    settings.filePath = path.isEmpty() ? defaultFilePath() : path;

    QFile file(settings.filePath);
    if (!file.exists())
        return settings; // 首次运行：使用默认配置
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return settings;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = parseError.errorString();
        return settings;
    }

    ShowSettings loaded = fromJson(doc.object());
    loaded.filePath = settings.filePath;
    return loaded;
}

bool ShowSettings::save(const QString &path, QString *error) const
{
    QString target = path;
    if (target.isEmpty())
        target = filePath.isEmpty() ? defaultFilePath() : filePath;

    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

QJsonObject ShowSettings::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("schema"), QStringLiteral("lightshow-settings"));
    obj.insert(QStringLiteral("version"), 1);

    QJsonObject redundancyObj;
    redundancyObj.insert(QStringLiteral("enabled"), redundancy.enabled);
    redundancyObj.insert(QStringLiteral("mode"), redundancy.mode);
    redundancyObj.insert(QStringLiteral("nodeId"), redundancy.nodeId);
    redundancyObj.insert(QStringLiteral("priority"), redundancy.priority);
    redundancyObj.insert(QStringLiteral("listenIp"), redundancy.listenIp);
    redundancyObj.insert(QStringLiteral("listenPort"), static_cast<int>(redundancy.listenPort));
    redundancyObj.insert(QStringLiteral("peerIp"), redundancy.peerIp);
    redundancyObj.insert(QStringLiteral("peerPort"), static_cast<int>(redundancy.peerPort));
    redundancyObj.insert(QStringLiteral("epoch"), redundancy.epoch);
    redundancyObj.insert(QStringLiteral("lostThreshold"), redundancy.lostThreshold);
    obj.insert(QStringLiteral("redundancy"), redundancyObj);
    return obj;
}

ShowSettings ShowSettings::fromJson(const QJsonObject &obj)
{
    ShowSettings settings;
    const QJsonObject redundancyObj = obj.value(QStringLiteral("redundancy")).toObject();
    settings.redundancy.enabled = redundancyObj.value(QStringLiteral("enabled")).toBool(false);
    settings.redundancy.mode = redundancyObj.value(QStringLiteral("mode"))
                                   .toString(QStringLiteral("master"));
    if (settings.redundancy.mode != QStringLiteral("slave"))
        settings.redundancy.mode = QStringLiteral("master");
    settings.redundancy.nodeId =
        redundancyObj.value(QStringLiteral("nodeId")).toString(QStringLiteral("A"));
    settings.redundancy.priority = redundancyObj.value(QStringLiteral("priority")).toInt(1);
    settings.redundancy.listenIp =
        redundancyObj.value(QStringLiteral("listenIp")).toString(QStringLiteral("0.0.0.0"));
    settings.redundancy.listenPort =
        static_cast<quint16>(redundancyObj.value(QStringLiteral("listenPort")).toInt(19010));
    settings.redundancy.peerIp =
        redundancyObj.value(QStringLiteral("peerIp")).toString(QStringLiteral("127.0.0.1"));
    settings.redundancy.peerPort =
        static_cast<quint16>(redundancyObj.value(QStringLiteral("peerPort")).toInt(19010));
    settings.redundancy.epoch = redundancyObj.value(QStringLiteral("epoch")).toInt(0);
    settings.redundancy.lostThreshold =
        qBound(1, redundancyObj.value(QStringLiteral("lostThreshold")).toInt(3), 600);
    return settings;
}

} // namespace ls
