#ifndef LS_SETTINGS_H
#define LS_SETTINGS_H

#include <QJsonObject>
#include <QString>

namespace ls {

/**
 * 热备（主从机）设置：写在程序配置文件里，与具体项目无关。
 * 一台机器上跑一份配置：界面保存后写入配置文件，下次启动自动加载。
 */
struct RedundancySettings {
    bool enabled = false;                             // 是否启用热备
    QString mode = QStringLiteral("master");         // master 主机 / slave 从机
    QString nodeId = QStringLiteral("A");             // 本机节点标识（心跳里带）
    int priority = 1;                                 // 优先级（数值大的优先当主机）
    QString listenIp = QStringLiteral("0.0.0.0");     // UDP 监听地址（0.0.0.0 = 所有网卡）
    quint16 listenPort = 19010;                       // UDP 监听端口
    QString peerIp = QStringLiteral("127.0.0.1");    // 对端（另一台机器）地址
    quint16 peerPort = 19010;                         // 对端端口
    int epoch = 0;                // 任期号：每次接管 +1，用于双主仲裁
    int lostThreshold = 3;        // 判定主机失联的连续心跳丢失次数（心跳每秒一次）

    /** 主机模式：不下发指令，做主控；从机模式：跟随主机时间，待命。 */
    bool isMaster() const { return mode != QStringLiteral("slave"); }
};

/**
 * 程序级配置文件：与项目无关的全局设置（目前只有热备）。
 * 默认写在程序所在目录的 show-settings.json；程序目录不可写时退回用户配置目录。
 */
class ShowSettings {
public:
    /** 配置文件路径：优先程序目录，其次用户配置目录。 */
    static QString defaultFilePath();

    /** 读取配置；文件不存在时返回默认配置（热备关闭）。 */
    static ShowSettings load(const QString &path = QString(), QString *error = nullptr);

    /** 写入配置（原子写入）。 */
    bool save(const QString &path = QString(), QString *error = nullptr) const;

    QJsonObject toJson() const;
    static ShowSettings fromJson(const QJsonObject &obj);

    RedundancySettings redundancy;
    QString filePath; ///< 实际使用的配置文件路径
};

} // namespace ls

#endif // LS_SETTINGS_H
