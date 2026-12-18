#ifndef LS_APPLICATION_H
#define LS_APPLICATION_H

#include "Clock.h"
#include "Control.h"
#include "Gateway.h"
#include "Project.h"
#include "Queue.h"
#include "Settings.h"
#include "Timeline.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

#include <memory>
#include <vector>

namespace ls {

/**
 * 队列运行时：把队列对象移入独立 QThread，时钟 tick 与事件触发都在该线程执行。
 * 队列的开始/停止/时间信号来自项目定时器（Project），跨线程用队列连接投递。
 */
class QueueRuntime : public QObject {
    Q_OBJECT
public:
    explicit QueueRuntime(std::unique_ptr<IQueue> queue, Project *project, QObject *parent = nullptr);
    ~QueueRuntime() override;

    void start();
    void stop();
    bool isRunning() const { return m_running; }
    IQueue *queue() const { return m_queue.get(); }
    /** 所属项目：队列的信号来源。 */
    Project *project() const { return m_project; }
    void setProject(Project *project);

signals:
    void eventTriggered(const QString &eventId, const ls::EventPayload &payload);

private:
    std::unique_ptr<IQueue> m_queue;
    QueueBase *m_base = nullptr;
    Project *m_project = nullptr;
    QThread *m_thread = nullptr;
    bool m_running = false;
};

/**
 * 双机热备基础：心跳、角色选举、主备切换。
 *
 * 协议（UDP + JSON 行）：
 *   - 双方每秒互发心跳：{nodeId, priority, role, epoch, clockMs, showRunning,
 *                         projectId, startTimeMs}
 *   - epoch 是「任期号」：主机每次接管都会 +1。对端看到的任期更大就自动降级，
 *     避免主死机后旧主机复活造成双主同时下发指令。
 *   - startTimeMs 是本机启动时刻：两边都是主机时，启动早的当主机，晚的降为从机。
 *   - 从机连续 lostThreshold 次收不到主机心跳即判定主机失联，触发接管。
 *
 * 网络分区时两边可能同时下发指令（两台机器没有法定人数机制）；
 * 网络恢复后任期号更大的那台保持主机，另一台自动降级，冲突随之解除。
 */
class RedundancyPeer : public QObject {
    Q_OBJECT
public:
    explicit RedundancyPeer(QObject *parent = nullptr);

    void configure(const QString &nodeId, int priority, const QString &peer);
    void start();
    void stop();
    bool isMaster() const { return m_master; }
    void setLocalClockMs(qint64 ms) { m_localClockMs = ms; }
    /** 本机演出是否在运行：写进心跳，让对端知道该接管的演出状态。 */
    void setLocalShowRunning(bool running) { m_localShowRunning = running; }
    /** 本机项目标识：写进心跳，对端项目不一致时给出提示。 */
    void setLocalProjectId(const QString &projectId) { m_localProjectId = projectId; }
    /**
     * 本机启动时刻（毫秒时间戳）：两边都是主机时用它仲裁，启动早的当主机。
     * 两台机器的系统时间要对齐（NTP），否则比较结果没有意义。
     */
    void setLocalStartTimeMs(qint64 ms) { m_localStartTimeMs = ms; }
    qint64 localStartTimeMs() const { return m_localStartTimeMs; }
    /** 对端启动时刻：双主冲突时用来决定谁是主机。 */
    qint64 peerStartTimeMs() const { return m_peerStartTimeMs; }
    /**
     * 按配置设定初始角色：
     *  - 锁定后不参与「按优先级的自动选举」；
     *  - 但主机失联时从机仍可接管升主；
     *  - 对端任期更大时仍会自动降级（防双主）。
     */
    void setRoleLocked(bool master);
    bool isRoleLocked() const { return m_roleLocked; }
    bool listen(const QString &ip, quint16 port, QString *error = nullptr);
    void stopListening();
    bool isListening() const;
    QString listenEndpoint() const;
    void setPeerAddress(const QString &ip, quint16 port);
    QString peerEndpoint() const;
    qint64 peerClockMs() const { return m_peerClockMs; }
    bool peerSeen() const { return !m_peerNodeId.isEmpty(); }
    QString peerNodeId() const { return m_peerNodeId; }
    /** 对端是否报告演出在运行：接管时要沿用它继续演出。 */
    bool peerShowRunning() const { return m_peerShowRunning; }
    /** 对端项目标识：与本机不一致时说明两台机器跑的不是同一个项目。 */
    QString peerProjectId() const { return m_peerProjectId; }
    /** 对端角色：心跳里的 master / standby。 */
    bool peerIsMaster() const { return m_peerIsMaster; }
    /** 连续丢失心跳次数（达到阈值即判定主机失联）。 */
    int missedCount() const { return m_missed; }
    /** 判定主机失联所需连续丢失的心跳次数。 */
    void setLostThreshold(int count) { m_lostThreshold = qMax(1, count); }
    int lostThreshold() const { return m_lostThreshold; }
    /** 任期号：接管时递增，用于双主仲裁。 */
    int epoch() const { return m_epoch; }
    void setEpoch(int epoch) { m_epoch = epoch; }
    /** 对端任期号。 */
    int peerEpoch() const { return m_peerEpoch; }
    /** 本机是否因为主机失联而接管升主。 */
    bool isPromoted() const { return m_promoted; }

    /**
     * 接管：从机升为主机，任期号 +1（取本机与对端任期的较大者再加一）。
     * 发出 roleChanged 与 promotedToMaster 两个信号。
     */
    void promoteToMaster();

    void onPeerHeartbeat(const QByteArray &line);

signals:
    void roleChanged(bool isMaster);
    void heartbeatReady(const QByteArray &line);
    void peerClockReceived(qint64 clockMs);
    /** 判定主机失联：从机据此接管演出。 */
    void peerLost();
    /** 角色升级：从机接管后成为主机。 */
    void promotedToMaster(int epoch);
    /**
     * 被对端仲裁降级（对端任期更大，或双主时对端启动更早）：
     * 本机已经不是主机，启动角色要一并改成从机并写回配置文件。
     */
    void demotedByPeer(int epoch);

private slots:
    void onTimeout();
    void onReadyRead();

private:
    void setMaster(bool master);
    void sendHeartbeat();
    /** 按优先级与节点标识比较：返回 true 表示对端应当当主机。 */
    bool peerWins() const;

    QTimer m_timer;
    QString m_nodeId = QStringLiteral("A");
    int m_priority = 1;
    QString m_peer;
    qint64 m_localClockMs = 0;
    bool m_master = true;
    int m_missed = 0;
    QString m_peerNodeId;
    int m_peerPriority = -1;
    qint64 m_peerClockMs = 0;
    bool m_roleLocked = false;
    bool m_localShowRunning = false;
    QString m_localProjectId;
    qint64 m_localStartTimeMs = 0;   // 本机启动时刻（双主仲裁用）
    qint64 m_peerStartTimeMs = 0;    // 对端启动时刻
    bool m_peerShowRunning = false;
    QString m_peerProjectId;
    bool m_peerIsMaster = true;
    bool m_peerRoleKnown = false; // 对端心跳里是否带了角色字段
    int m_lostThreshold = 3;   // 连续 3 秒收不到心跳即判定主机失联
    int m_epoch = 0;           // 本机任期号
    int m_peerEpoch = 0;       // 对端任期号
    bool m_peerLostEmitted = false;
    int m_peerStandbyCount = 0; // 连续看到「对端也是从机」的次数
    bool m_promoted = false;    // 是否因主机失联而接管升主
    class QUdpSocket *m_rxSocket = nullptr;
    class QUdpSocket *m_txSocket = nullptr;
    QString m_peerIp;
    quint16 m_peerPort = 0;
};

/**
 * 应用门面：项目装载、时钟控制、外部控制、网关调度、双机热备。
 */
class ShowApplication : public QObject {
    Q_OBJECT
public:
    explicit ShowApplication(QObject *parent = nullptr);
    ~ShowApplication() override;

    bool loadProject(const QString &path, QString *error = nullptr);

    /** 程序级配置（热备模式与 UDP 监听）：启动时自动加载。 */
    const ls::ShowSettings &settings() const { return m_settings; }
    /** 应用热备设置：立即生效（启停 UDP 监听），配置由界面写入配置文件。 */
    bool applyRedundancySettings(const RedundancySettings &settings, QString *error = nullptr);
    /** 热备状态描述（界面显示）。 */
    QString redundancyStatus() const;
    /** 运行时角色（当前是主机还是从机）：接管升主后与配置项里的启动角色可能不同。 */
    bool isRedundancyMaster() const;
    /** 运行时任期号：接管一次 +1，跨重启保持递增。 */
    int redundancyEpoch() const;
    /**
     * 保存项目：每次保存都刷新项目的「更新时间」，
     * 「创建时间」在项目首次落盘时确定，之后不再变化。
     */
    bool saveProject(const QString &path, QString *error = nullptr);

    /** 新建空白项目（含一个本地网关），供 UI 从零编辑。 */
    bool newProject(const QString &name, QString *error = nullptr);

    /** 关闭项目：清除项目属性并清空队列，回到未打开项目的状态。 */
    void closeProject();

    const Project *project() const { return m_project.get(); }
    ClockController *clock() { return &m_clock; }
    TimelineController *timeline() { return &m_timeline; }
    QList<IGateway *> gateways() const { return m_gateways; }

    /** 已加载队列（所有权在运行时中）；UI 只在停止状态下修改。 */
    QList<IQueue *> queues() const;
    IQueue *findQueueObject(const QString &queueId) const;
    bool isRunning() const { return m_showRunning; }

    bool addQueue(std::unique_ptr<IQueue> queue, QString *error = nullptr);
    bool removeQueue(const QString &queueId, QString *error = nullptr);
    bool moveQueue(const QString &queueId, int delta, QString *error = nullptr);

    /** 测试注入网关（不拥有所有权）。 */
    void registerGateway(IGateway *gateway);

    /** 应用新的网关配置（新增/修改/删除），重建运行时网关。 */
    bool applyGateways(const QList<GatewaySpec> &specs, QString *error = nullptr);

    bool startControl(const QString &url, QString *error = nullptr);
    void stopControl();

    void startShow();
    void pauseShow();
    void stopShow();
    void seek(qint64 ms);

    /** 队列使能状态：切换后该队列才会按时间触发事件。 */
    void setQueueEnabled(const QString &queueId, bool enabled);

    /** 队列名称（UI 中可编辑）。 */
    void setQueueName(const QString &queueId, const QString &name);

    /** 项目卡片属性：名称、时间制。 */
    void setProjectName(const QString &name);
    void setProjectTimeFormat(const QString &format);

    /** 开始/结束表演时间（当日 0 点起的毫秒，-1 表示未设置）。 */
    void setProjectShowTimes(qint64 startMs, qint64 endMs);

    /**
     * 批量写入项目属性：key 与属性 schema 一致，
     * schema 里新增的普通属性也能直接写入。
     */
    void setProjectProperties(const QVariantMap &changes);

    /** 项目 UI 属性（与队列/事件同一套可视属性）。 */
    void setProjectUi(const UiVisualSpec &spec);
    ControlResponse handleControl(const ControlRequest &request);

public slots:
    void onControlRequest(const ls::ControlRequest &request);
    void onPeerHeartbeat(const QByteArray &line);

signals:
    void logMessage(int level, const QString &message);
    void statusChanged();
    void eventDispatched(const QString &eventId, const ls::CommandResult &result);

private slots:
    /** 热备角色变化（升主或降级）：把角色与任期写回程序配置文件。 */
    void onRedundancyRoleChanged(bool isMaster);
    /** 判定主机失联：从机据此接管。 */
    void onRedundancyPeerLost();
    /** 接管升主：继续当前的表演运行。 */
    void onRedundancyPromoted(int epoch);
    /** 被对端仲裁降级：启动角色写成从机并保存到配置文件。 */
    void onRedundancyDemotedByPeer(int epoch);

private:
    void dispatchEvent(const QString &queueId, const QString &eventId, const EventPayload &payload);
    /**
     * 把项目的开始/停止/时间信号同时分发给时间轴与所有当前队列。
     * 时间轴在主线程（直接连接）；队列在各自线程（队列连接投递）。
     */
    void connectProjectSignals(Project *project);
    /** 网关归属项目：解析本次下发使用的网关（项目内第一个启用的网关）。 */
    /** 解析要发送的网关：队列关联了网关就用它，否则用项目默认网关。 */
    IGateway *resolveGateway(const IQueue *queue = nullptr) const;
    /** 按网关配置创建运行时网关（含点表插件与协议适配器）。 */
    std::unique_ptr<ModbusGateway> createRuntimeGateway(
        const GatewaySpec &spec, const QHash<QString, ControlPointTable> *methodTables,
        QString *error = nullptr);
    void clearRuntime();
    /** 把项目表演区间同步给所有队列，供触发门禁与 UI 灰显保持一致。 */
    void syncShowWindowToQueues();
    void configureRedundancy();
    /** 接管演出：本地没在跑时从主机最后的位置接着演；已在跑则保持运行。 */
    void takeoverShow();
    /** 把当前任期号写回程序配置文件（启动角色不在这里改）。 */
    void persistRedundancyState();
    /** 表演开始时间从「未设置」变成具体时刻：事件时间由绝对时刻换算为相对演出起点。 */
    void shiftEventTimesToShowStart(qint64 startMs);
    /** 「事件限制在表演时间内」打开时：把越界的事件拉回表演区间。 */
    void clampEventTimesToShowWindow();
    /** 心跳里带本地状态：演出是否在跑、项目标识。 */
    void updateRedundancyLocalState();

    std::unique_ptr<Project> m_project;
    ls::ShowSettings m_settings;
    ClockController m_clock;
    TimelineController m_timeline;
    std::vector<std::unique_ptr<QueueRuntime>> m_runtimes;
    std::vector<std::unique_ptr<IGateway>> m_ownedGateways;
    QList<IGateway *> m_gateways;
    std::vector<std::unique_ptr<IControlServer>> m_controlServers;
    RedundancyPeer m_redundancy;
    bool m_showRunning = false;
};

} // namespace ls

#endif // LS_APPLICATION_H
