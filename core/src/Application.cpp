#include "lightshow/Application.h"

#include "lightshow/ProjectCrypto.h"

#include "lightshow/ComponentPlugin.h"
#include "lightshow/EventMethod.h"
#include "lightshow/PointTablePlugin.h"
#include "lightshow/Protocol.h"
#include "lightshow/Settings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostInfo>
#include <QJsonValue>
#include <QSaveFile>
#include <QUdpSocket>

namespace ls {
namespace {

/**
 * 当前时间（精确到秒）：项目文件里的创建/更新时间按秒存储，
 * 内存里也保持同样的精度，读回写回才不会差出毫秒。
 */
QDateTime nowSeconds()
{
    return QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch());
}

} // namespace

QueueRuntime::QueueRuntime(std::unique_ptr<IQueue> queue, Project *project, QObject *parent)
    : QObject(parent)
    , m_queue(std::move(queue))
    , m_base(dynamic_cast<QueueBase *>(m_queue.get()))
    , m_project(project)
{
}

QueueRuntime::~QueueRuntime()
{
    stop();
}

void QueueRuntime::setProject(Project *project)
{
    if (m_project == project)
        return;
    m_project = project;
}

void QueueRuntime::start()
{
    if (m_running || !m_base)
        return;
    m_thread = new QThread(this);
    m_queue->moveToThread(m_thread);
    // 项目的开始/停止/时间信号同时分发给队列：队列在自己的线程里，用队列连接投递。
    if (m_project) {
        connect(m_project, &Project::showStarted, m_base, &QueueBase::startWorker,
                Qt::QueuedConnection);
        connect(m_project, &Project::showStopped, m_base, &QueueBase::stopWorker,
                Qt::QueuedConnection);
        connect(m_project, &Project::timeTick, m_base, &QueueBase::onClockTick,
                Qt::QueuedConnection);
    }
    connect(m_base, &QueueBase::eventTriggered, this, &QueueRuntime::eventTriggered, Qt::QueuedConnection);
    m_thread->start();
    m_running = true;
}

void QueueRuntime::stop()
{
    if (!m_running || !m_base || !m_thread)
        return;
    QMetaObject::invokeMethod(m_base, "stopWorker", Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(m_base, [this]() {
        if (QCoreApplication::instance())
            m_base->moveToThread(QCoreApplication::instance()->thread());
    }, Qt::BlockingQueuedConnection);
    if (m_project)
        disconnect(m_project, nullptr, m_base, nullptr);
    m_thread->quit();
    m_thread->wait();
    m_thread->deleteLater();
    m_thread = nullptr;
    m_running = false;
}

RedundancyPeer::RedundancyPeer(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &RedundancyPeer::onTimeout);
    // 收发心跳的 UDP 套接字：接收端绑定监听地址，发送端按对端地址发。
    m_rxSocket = new QUdpSocket(this);
    m_txSocket = new QUdpSocket(this);
    connect(m_rxSocket, &QUdpSocket::readyRead, this, &RedundancyPeer::onReadyRead);
}

void RedundancyPeer::setRoleLocked(bool master)
{
    // 角色由配置选定：不再参与按优先级的自动选举。
    // 主机失联时从机仍可接管升主；对端任期更大时仍会自动降级。
    m_roleLocked = true;
    m_peerStandbyCount = 0;
    setMaster(master);
}

bool RedundancyPeer::listen(const QString &ip, quint16 port, QString *error)
{
    if (!m_rxSocket) {
        if (error) *error = QStringLiteral("UDP 接收套接字未就绪");
        return false;
    }
    QHostAddress address;
    const QString trimmed = ip.trimmed();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("0.0.0.0") || trimmed == QStringLiteral("*"))
        address = QHostAddress(QHostAddress::Any);
    else {
        address = QHostAddress(trimmed);
        if (address.isNull()) {
            if (error) *error = QStringLiteral("监听地址无效: ") + trimmed;
            return false;
        }
    }
    m_rxSocket->close();
    if (!m_rxSocket->bind(address, port)) {
        if (error) *error = m_rxSocket->errorString();
        return false;
    }
    return true;
}

void RedundancyPeer::stopListening()
{
    if (m_rxSocket)
        m_rxSocket->close();
}

bool RedundancyPeer::isListening() const
{
    return m_rxSocket && m_rxSocket->state() == QAbstractSocket::BoundState;
}

QString RedundancyPeer::listenEndpoint() const
{
    if (!isListening())
        return QString();
    return QStringLiteral("%1:%2").arg(m_rxSocket->localAddress().toString(),
                                       QString::number(m_rxSocket->localPort()));
}

void RedundancyPeer::setPeerAddress(const QString &ip, quint16 port)
{
    m_peerIp = ip.trimmed();
    m_peerPort = port;
}

QString RedundancyPeer::peerEndpoint() const
{
    if (m_peerIp.isEmpty() || m_peerPort == 0)
        return QString();
    return QStringLiteral("%1:%2").arg(m_peerIp, QString::number(m_peerPort));
}

void RedundancyPeer::onReadyRead()
{
    if (!m_rxSocket)
        return;
    while (m_rxSocket->hasPendingDatagrams()) {
        QByteArray buffer;
        buffer.resize(static_cast<int>(m_rxSocket->pendingDatagramSize()));
        const qint64 read = m_rxSocket->readDatagram(buffer.data(), buffer.size());
        if (read < 0)
            continue;
        buffer.resize(static_cast<int>(read));
        onPeerHeartbeat(buffer);
    }
}

void RedundancyPeer::configure(const QString &nodeId, int priority, const QString &peer)
{
    m_nodeId = nodeId.isEmpty() ? QStringLiteral("A") : nodeId;
    m_priority = priority;
    m_peer = peer;
}

void RedundancyPeer::start()
{
    if (m_timer.isActive())
        return;
    m_timer.start();
    // 启动即发一次心跳，让对端立刻知道本机上线。
    // 这里不计入丢失计数：刚启动还没有「等待窗口」，不能马上判定主机失联。
    sendHeartbeat();
}

void RedundancyPeer::stop()
{
    m_timer.stop();
}

void RedundancyPeer::setMaster(bool master)
{
    if (m_master == master)
        return;
    m_master = master;
    emit roleChanged(master);
}

bool RedundancyPeer::peerWins() const
{
    // 优先级大的当主机；优先级相同则节点标识小的当主机（保证两台机器算出同一个结果）。
    return (m_peerPriority > m_priority)
        || (m_peerPriority == m_priority && !m_peerNodeId.isEmpty() && m_peerNodeId < m_nodeId);
}

void RedundancyPeer::onPeerHeartbeat(const QByteArray &line)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const QString nodeId = obj.value(QStringLiteral("nodeId")).toString();
    // 自己发给自己的心跳（对端地址填成本机）不算对端上线。
    if (nodeId == m_nodeId)
        return;
    m_peerNodeId = nodeId;
    m_peerPriority = obj.value(QStringLiteral("priority")).toInt(0);
    m_peerClockMs = obj.value(QStringLiteral("clockMs")).toVariant().toLongLong();
    m_peerEpoch = obj.value(QStringLiteral("epoch")).toInt(0);
    m_peerShowRunning = obj.value(QStringLiteral("showRunning")).toBool(false);
    m_peerProjectId = obj.value(QStringLiteral("projectId")).toString();
    m_peerStartTimeMs = obj.value(QStringLiteral("startTimeMs")).toVariant().toLongLong();
    // 角色字段可能缺席（旧版本对端）：缺席时按未知处理，不参与「双双待命」的判断。
    const QJsonValue roleValue = obj.value(QStringLiteral("role"));
    m_peerRoleKnown = roleValue.isString();
    m_peerIsMaster = m_peerRoleKnown && roleValue.toString() == QStringLiteral("master");
    // 收到心跳：对端在线，丢失计数清零。
    m_missed = 0;
    m_peerLostEmitted = false;
    emit peerClockReceived(m_peerClockMs);

    // 任期仲裁：对端任期更大 → 本机降级，避免旧主机复活造成双主同时下发指令。
    if (m_peerEpoch > m_epoch) {
        m_epoch = m_peerEpoch; // 采用对端任期：下次接管在此基础上再加一
        if (m_master) {
            setMaster(false);
            emit demotedByPeer(m_epoch);
        }
        return;
    }
    // 同任期两边都是主机：启动早的当主机，晚的降为从机。
    if (m_master && m_peerRoleKnown && m_peerIsMaster && m_peerEpoch == m_epoch) {
        if (m_peerStartTimeMs > 0 && m_localStartTimeMs > 0) {
            // 启动时间可比：启动早的当主机。
            if (m_peerStartTimeMs < m_localStartTimeMs) {
                setMaster(false);
                emit demotedByPeer(m_epoch);
            }
            return;
        }
        // 拿不到启动时间（旧版本对端）：按优先级与节点标识仲裁，输的一方降为从机。
        if (peerWins()) {
            setMaster(false);
            emit demotedByPeer(m_epoch);
        }
        return;
    }
    // 两边都是从机：连续若干次没等到主机，优先级高的一方接管（避免双双待命）。
    if (!m_master && m_peerRoleKnown && !m_peerIsMaster) {
        if (++m_peerStandbyCount >= m_lostThreshold && !peerWins())
            promoteToMaster();
        return;
    }
    m_peerStandbyCount = 0;

    if (m_roleLocked)
        return; // 角色已在配置里选定：不参与自动选举
    setMaster(!peerWins());
}

void RedundancyPeer::sendHeartbeat()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("nodeId"), m_nodeId);
    obj.insert(QStringLiteral("priority"), m_priority);
    obj.insert(QStringLiteral("role"), m_master ? QStringLiteral("master") : QStringLiteral("standby"));
    obj.insert(QStringLiteral("epoch"), m_epoch);
    obj.insert(QStringLiteral("clockMs"), static_cast<qint64>(m_localClockMs));
    obj.insert(QStringLiteral("showRunning"), m_localShowRunning);
    obj.insert(QStringLiteral("projectId"), m_localProjectId);
    obj.insert(QStringLiteral("startTimeMs"), static_cast<qint64>(m_localStartTimeMs));
    const QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    emit heartbeatReady(line);
    if (!m_txSocket || m_peerIp.isEmpty() || m_peerPort == 0)
        return;
    QHostAddress address(m_peerIp);
    if (address.isNull()) {
        // 允许填主机名：解析一次再发。
        const QHostInfo info = QHostInfo::fromName(m_peerIp);
        if (!info.addresses().isEmpty())
            address = info.addresses().first();
    }
    if (address.isNull())
        return;
    m_txSocket->writeDatagram(line, address, m_peerPort);
}

void RedundancyPeer::promoteToMaster()
{
    // 任期号取本机与对端的较大者再加一：谁接管谁就是最新的一任。
    const int newEpoch = qMax(m_epoch, m_peerEpoch) + 1;
    m_epoch = newEpoch;
    m_peerLostEmitted = false;
    m_peerStandbyCount = 0;
    m_promoted = true;
    setMaster(true);
    emit promotedToMaster(newEpoch);
}

void RedundancyPeer::onTimeout()
{
    sendHeartbeat();
    if (m_peer.isEmpty())
        return; // 没有配置对端：无从判断失联
    if (m_master)
        return; // 主机：对端失联不影响本机继续演出
    if (++m_missed < m_lostThreshold)
        return;
    if (m_peerLostEmitted)
        return; // 已经报过失联：不重复触发
    m_peerLostEmitted = true;
    emit peerLost();
}

ShowApplication::ShowApplication(QObject *parent)
    : QObject(parent)
{
    // 时间轴的演出时间由项目定时器驱动，这里只同步时钟的时长与状态。
    m_timeline.bindClockMeta(&m_clock);
    // 心跳里带上本地演出时间：从机据此跟随主机。
    connect(&m_clock, &ClockController::tick, this, [this] {
        m_redundancy.setLocalClockMs(m_clock.currentMs());
    });
    connect(&m_redundancy, &RedundancyPeer::peerClockReceived, this, [this](qint64 clockMs) {
        // 从机跟随主机时间：主机在跑时，从机的演出时间对齐过去。
        if (!m_settings.redundancy.enabled || m_redundancy.isMaster())
            return;
        if (!m_showRunning)
            return;
        if (qAbs(m_clock.currentMs() - clockMs) > 50)
            m_clock.seek(clockMs);
    });
    // 角色变化：任期号要落回程序配置文件，启动角色仍由配置项决定。
    connect(&m_redundancy, &RedundancyPeer::roleChanged, this, &ShowApplication::onRedundancyRoleChanged);
    // 判定主机失联：从机接管并升为主机。
    connect(&m_redundancy, &RedundancyPeer::peerLost, this, &ShowApplication::onRedundancyPeerLost);
    // 升主：继续当前的表演运行。
    connect(&m_redundancy, &RedundancyPeer::promotedToMaster, this, &ShowApplication::onRedundancyPromoted);
    // 被对端仲裁降级：启动角色一并写成从机。
    connect(&m_redundancy, &RedundancyPeer::demotedByPeer, this, &ShowApplication::onRedundancyDemotedByPeer);
    // 本机启动时刻：两边都是主机时用它仲裁（启动早的当主机）。
    m_redundancy.setLocalStartTimeMs(QDateTime::currentMSecsSinceEpoch());
    // 程序配置：启动即加载；热备开启时自动进入 UDP 监听。
    // 放在信号连接之后：热备一启动就会先发一轮心跳，判定失联的处理器必须已经就位，
    // 否则启动瞬间的失联信号会被丢掉，接管不会发生。
    m_settings = ShowSettings::load();
    applyRedundancySettings(m_settings.redundancy);
}

void ShowApplication::onRedundancyRoleChanged(bool isMaster)
{
    // 角色变了（接管升主或降级）：只有任期号落盘，
    // 启动角色（主机/从机）始终由配置项决定，接管不改写它。
    persistRedundancyState();
    emit logMessage(1, isMaster ? QStringLiteral("本机已升为主机（任期 %1）").arg(m_redundancy.epoch())
                                : QStringLiteral("本机降为从机（任期 %1）").arg(m_redundancy.epoch()));
    emit statusChanged();
}

void ShowApplication::onRedundancyPeerLost()
{
    if (m_redundancy.isMaster())
        return; // 本机是主机：对端失联不影响本机继续演出
    emit logMessage(2, QStringLiteral("连续 %1 秒收不到主机心跳，本机接管")
                           .arg(m_redundancy.lostThreshold()));
    // 接管：任期 +1，本机成为主机。
    m_redundancy.promoteToMaster();
}

void ShowApplication::onRedundancyPromoted(int epoch)
{
    emit logMessage(1, QStringLiteral("已接管为主机（任期 %1），继续当前表演").arg(epoch));
    takeoverShow();
}

void ShowApplication::onRedundancyDemotedByPeer(int epoch)
{
    // 被对端仲裁成从机（对端任期更大，或双主时对端启动更早）：
    // 启动角色一并写成从机并落盘，下次启动不再和主机抢角色。
    m_settings.redundancy.mode = QStringLiteral("slave");
    persistRedundancyState();
    emit logMessage(1, QStringLiteral("已降为从机并保存到配置文件（任期 %1）").arg(epoch));
    emit statusChanged();
}

void ShowApplication::takeoverShow()
{
    if (!m_project) {
        emit logMessage(2, QStringLiteral("接管失败：本机没有加载项目，无法继续演出"));
        return;
    }
    if (m_showRunning) {
        // 本机一直在跟着主机跑：演出本身继续运行，只是从「不下发指令」变成「下发指令」。
        emit logMessage(1, QStringLiteral("接管完成：演出继续运行（当前 %1 ms）")
                               .arg(m_clock.currentMs()));
        emit statusChanged();
        return;
    }
    // 本机没在跑：从主机最后的位置接着演，避免把已经演过的部分重放一遍。
    const qint64 targetMs = qMax<qint64>(0, m_redundancy.peerClockMs());
    m_clock.seek(targetMs);
    const qint64 nowMs = m_clock.currentMs();
    m_project->syncTime(nowMs);
    m_timeline.setCurrentMs(nowMs);
    for (auto &runtime : m_runtimes)
        runtime->start();
    m_clock.start();
    m_showRunning = true;
    m_project->startTimer(); // → showStarted / timeTick：分发给时间轴与所有队列
    updateRedundancyLocalState();
    emit statusChanged();
    emit logMessage(1, QStringLiteral("接管完成：从 %1 继续演出").arg(nowMs));
}

void ShowApplication::persistRedundancyState()
{
    // 只把任期号写回配置文件：任期号必须跨重启保持递增，才能防住旧主机复活。
    // 启动角色（mode）不在这里改：它由配置项决定，程序启动时按它进入。
    m_settings.redundancy.epoch = m_redundancy.epoch();
    QString error;
    if (!m_settings.save(QString(), &error))
        emit logMessage(3, QStringLiteral("热备配置保存失败: ") + error);
}

void ShowApplication::updateRedundancyLocalState()
{
    // 心跳里带上演出状态与项目标识：对端据此判断该接管的演出。
    m_redundancy.setLocalShowRunning(m_showRunning);
    m_redundancy.setLocalProjectId(m_project ? m_project->meta.id : QString());
}

bool ShowApplication::applyRedundancySettings(const RedundancySettings &settings, QString *error)
{
    // 入参可能就是 m_settings.redundancy 本身（程序启动时按配置加载就是这条路），
    // 先取一份拷贝，前后比较才拿得到真正的「改动前」状态。
    const RedundancySettings incoming = settings;
    // 监听失败时回滚到旧配置：界面显示的状态必须与实际监听一致。
    const RedundancySettings previous = m_settings.redundancy;
    // 角色只在操作员显式改「主机/从机」时才切换：
    //  - 改端口、改阈值等参数不碰当前角色（接管升主后的角色不会被无关改动顶掉）；
    //  - 程序启动时按配置项里的角色进入（配置项决定是否自动启动与以什么角色启动）。
    const bool roleChanged = (previous.mode != incoming.mode);
    // 第一次应用（程序启动时按配置进入）：角色必须按配置项定下来。
    const bool firstApply = !m_redundancy.isRoleLocked();
    m_settings.redundancy = incoming;
    const QString peerText = incoming.peerIp.isEmpty()
        ? QString()
        : QStringLiteral("%1:%2").arg(incoming.peerIp, QString::number(incoming.peerPort));
    m_redundancy.configure(incoming.nodeId, incoming.priority, peerText);
    m_redundancy.setPeerAddress(incoming.peerIp, incoming.peerPort);
    // 任期号取配置与当前值的较大者：接管升主后不会被旧配置覆盖回去。
    m_redundancy.setEpoch(qMax(incoming.epoch, m_redundancy.epoch()));
    m_settings.redundancy.epoch = m_redundancy.epoch();
    m_redundancy.setLostThreshold(incoming.lostThreshold);
    m_redundancy.stopListening();
    if (!incoming.enabled) {
        m_redundancy.stop();
        emit statusChanged();
        return true;
    }
    // 角色：配置里换了主机/从机才切换；其余字段改动不动当前角色。
    if (roleChanged || firstApply)
        m_redundancy.setRoleLocked(incoming.isMaster());
    QString listenError;
    if (!m_redundancy.listen(incoming.listenIp, incoming.listenPort, &listenError)) {
        if (error) *error = listenError;
        m_redundancy.stop();
        // 回到旧配置：旧配置仍然可用（端口没被占用的话）。
        m_settings.redundancy = previous;
        const QString previousPeerText = previous.peerIp.isEmpty()
            ? QString()
            : QStringLiteral("%1:%2").arg(previous.peerIp, QString::number(previous.peerPort));
        m_redundancy.configure(previous.nodeId, previous.priority, previousPeerText);
        m_redundancy.setPeerAddress(previous.peerIp, previous.peerPort);
        m_redundancy.setEpoch(qMax(previous.epoch, m_redundancy.epoch()));
        m_redundancy.setLostThreshold(previous.lostThreshold);
        if (previous.enabled) {
            QString rollbackError;
            // 回滚：角色也回到旧配置（本次调用改过角色，或角色还没定过）。
            if (roleChanged || firstApply)
                m_redundancy.setRoleLocked(previous.isMaster());
            if (!m_redundancy.listen(previous.listenIp, previous.listenPort, &rollbackError))
                m_redundancy.stop();
            else
                m_redundancy.start();
        }
        emit logMessage(3, QStringLiteral("热备监听失败: ") + listenError);
        emit statusChanged();
        return false;
    }
    m_redundancy.start();
    emit logMessage(1, QStringLiteral("热备已启用：%1，监听 %2，对端 %3")
                        .arg(incoming.isMaster() ? QStringLiteral("主机") : QStringLiteral("从机"),
                             m_redundancy.listenEndpoint(), m_redundancy.peerEndpoint()));
    emit statusChanged();
    return true;
}

QString ShowApplication::redundancyStatus() const
{
    if (!m_settings.redundancy.enabled)
        return QStringLiteral("未启用");
    // 开头是「当前角色」：接管升主后与配置里的启动角色可能不同，要说清楚。
    QString status = m_redundancy.isMaster() ? QStringLiteral("主机")
                                              : QStringLiteral("从机");
    if (m_redundancy.isMaster() != m_settings.redundancy.isMaster()) {
        status += QStringLiteral("（启动角色：%1）")
                      .arg(m_settings.redundancy.isMaster() ? QStringLiteral("主机")
                                                             : QStringLiteral("从机"));
    }
    status += QStringLiteral(" · 任期 %1").arg(m_redundancy.epoch());
    // 本机启动时刻：双主仲裁时用它比谁更早，两台机器的状态行可以直接对照。
    if (m_redundancy.localStartTimeMs() > 0) {
        status += QStringLiteral(" · 启动 %1")
                      .arg(QDateTime::fromMSecsSinceEpoch(m_redundancy.localStartTimeMs())
                               .toString(QStringLiteral("HH:mm:ss")));
    }
    status += QStringLiteral(" · 监听 %1").arg(m_redundancy.listenEndpoint());
    const QString peer = m_redundancy.peerEndpoint();
    if (!peer.isEmpty())
        status += QStringLiteral(" · 对端 %1").arg(peer);
    status += m_redundancy.peerSeen() ? QStringLiteral(" · 对端在线")
                                       : QStringLiteral(" · 对端未上线");
    if (m_redundancy.isPromoted())
        status += QStringLiteral(" · 已接管主机");
    return status;
}

bool ShowApplication::isRedundancyMaster() const
{
    // 运行时角色：接管升主后为 true，与配置项里的启动角色可能不同。
    return m_redundancy.isMaster();
}

int ShowApplication::redundancyEpoch() const
{
    return m_redundancy.epoch();
}

ShowApplication::~ShowApplication()
{
    stopShow();
    stopControl();
    m_redundancy.stop();
    clearRuntime();
}

void ShowApplication::clearRuntime()
{
    for (auto &runtime : m_runtimes)
        runtime.reset();
    m_runtimes.clear();
    m_ownedGateways.clear();
    m_gateways.clear();
    // 热备心跳不停：换项目、关闭项目都要保持主备关系。
}

void ShowApplication::syncShowWindowToQueues()
{
    const qint64 startMs = m_project ? m_project->meta.showStartMs : -1;
    const qint64 endMs = m_project ? m_project->meta.showEndMs : -1;
    for (auto &runtime : m_runtimes) {
        IQueue *queue = runtime ? runtime->queue() : nullptr;
        if (queue)
            QMetaObject::invokeMethod(queue, "setShowWindow", Qt::AutoConnection,
                                      Q_ARG(qint64, startMs), Q_ARG(qint64, endMs));
    }
}

void ShowApplication::connectProjectSignals(Project *project)
{
    if (!project)
        return;
    // 时间轴在主线程：直接连接。
    connect(project, &Project::showStarted, &m_timeline, &TimelineController::onShowStarted);
    connect(project, &Project::showStopped, &m_timeline, &TimelineController::onShowStopped);
    connect(project, &Project::timeTick, &m_timeline, &TimelineController::onClockTick);
    // 队列在各自的线程：由 QueueRuntime 用队列连接投递项目的三个信号。
    for (auto &runtime : m_runtimes)
        runtime->setProject(project);
}

void ShowApplication::registerGateway(IGateway *gateway)
{
    if (gateway && !m_gateways.contains(gateway))
        m_gateways.append(gateway);
}

std::unique_ptr<ModbusGateway> ShowApplication::createRuntimeGateway(
    const GatewaySpec &spec, const QHash<QString, ControlPointTable> *methodTables,
    QString *error)
{
    GatewaySpec runtimeSpec = spec;

    // 点表插件：合并到网关点表，插件加载失败直接报错。
    QString pluginError;
    bool pluginOk = true;
    const ControlPointTable pluginTable =
        PointTablePluginManager::instance().mergedTable(spec.pointTablePlugins, &pluginOk, &pluginError);
    if (!pluginOk) {
        if (error) *error = QStringLiteral("点表插件加载失败: ") + pluginError.trimmed();
        return nullptr;
    }
    mergeControlPointTable(&runtimeSpec.table, pluginTable, true);
    if (!spec.pointTablePlugins.isEmpty())
        emit logMessage(1, QStringLiteral("网关 %1 已加载点表插件: %2")
                               .arg(spec.id, spec.pointTablePlugins.join(QStringLiteral(", "))));

    // 方法槽位点作为运行时兜底；插件或项目点表中已有同名点位时不覆盖。
    if (methodTables) {
        for (auto it = methodTables->constBegin(); it != methodTables->constEnd(); ++it) {
            for (const ControlPointSpec &point : it.value().points) {
                if (!runtimeSpec.table.findPoint(point.name))
                    runtimeSpec.table.points.append(point);
            }
        }
    }

    auto gateway = std::make_unique<ModbusGateway>(this);
    gateway->applySpec(runtimeSpec);

    // 连接参数：优先取上联（uplinkParams），其次取第一个下联端口。
    QVariantMap params = runtimeSpec.uplinkParams.value(runtimeSpec.uplinkType).toMap();
    if (params.isEmpty() && runtimeSpec.uplinkParams.contains(QStringLiteral("host")))
        params = runtimeSpec.uplinkParams; // 兼容扁平结构
    if (params.isEmpty() && !runtimeSpec.downlinkPorts.isEmpty()) {
        params = runtimeSpec.downlinkPorts.first().value(QStringLiteral("params")).toMap();
        if (params.size() == 1 && params.first().typeId() == QMetaType::QVariantMap)
            params = params.first().toMap(); // 展平 "<type>/<protocol>" 分组
    }

    const QString host = params.value(QStringLiteral("host"),
                                      params.value(QStringLiteral("remoteHost"))).toString();
    const quint16 port = static_cast<quint16>(params.value(QStringLiteral("port"),
                                                           params.value(QStringLiteral("remotePort"))).toUInt());
    const QString protocolText = (runtimeSpec.uplinkType.isEmpty()
                                  ? runtimeSpec.protocol : runtimeSpec.uplinkType).toLower();
    const bool isUdp = protocolText.contains(QStringLiteral("udp"));
    const bool isMqtt = protocolText.contains(QStringLiteral("mqtt"));

    if (!host.isEmpty() && port != 0) {
        if (isMqtt) {
#ifdef LS_HAS_MQTT
            auto *adapter = new MqttAdapter(gateway.get());
            adapter->setTopic(params.value(QStringLiteral("topic"),
                                           QStringLiteral("lightshow")).toString());
            adapter->setCredentials(params.value(QStringLiteral("username")).toString(),
                                    params.value(QStringLiteral("password")).toString());
            adapter->open(host, port, false);
            gateway->setAdapter(adapter);
#else
            if (error) *error = QStringLiteral("当前构建未启用 MQTT 模块，无法使用 MQTT 网关");
            return nullptr;
#endif
        } else if (isUdp) {
            auto *adapter = new UdpAdapter(gateway.get());
            adapter->open(host, port, false);
            gateway->setAdapter(adapter);
        } else {
            auto *adapter = new TcpAdapter(gateway.get());
            adapter->open(host, port, false);
            gateway->setAdapter(adapter);
        }
    }

    gateway->open();
    return gateway;
}

bool ShowApplication::applyGateways(const QList<GatewaySpec> &specs, QString *error)
{
    if (!m_project) {
        if (error) *error = QStringLiteral("没有可编辑的项目");
        return false;
    }
    const QHash<QString, ControlPointTable> methodTables =
        EventMethodRegistry::instance().buildAllMethodPointTables();

    std::vector<std::unique_ptr<ModbusGateway>> newGateways;
    QList<IGateway *> gatewayList;
    for (const GatewaySpec &spec : specs) {
        QString gatewayError;
        auto gateway = createRuntimeGateway(spec, &methodTables, &gatewayError);
        if (!gateway) {
            if (error) *error = gatewayError;
            return false;
        }
        gatewayList.append(gateway.get());
        newGateways.push_back(std::move(gateway));
    }

    m_ownedGateways.clear();
    m_gateways = gatewayList;
    for (auto &gateway : newGateways)
        m_ownedGateways.push_back(std::move(gateway));
    m_project->gateways = specs;
    emit statusChanged();
    return true;
}

bool ShowApplication::loadProject(const QString &path, QString *error)
{
    stopShow();
    emit logMessage(1, QStringLiteral("正在加载项目: ") + path);

    // 两阶段加载：队列/事件类型可能来自插件，先按项目配置加载插件再反序列化队列。
    PluginConfigData pluginConfig;
    if (!ProjectSerializer::loadPluginConfig(path, &pluginConfig, error))
        return false;
    const QString projectDir = QFileInfo(path).absolutePath();
    EventPluginManager &eventPlugins = EventPluginManager::instance();
    QueuePluginManager &queuePlugins = QueuePluginManager::instance();
    eventPlugins.addSearchPath(projectDir);
    eventPlugins.addSearchPath(projectDir + QStringLiteral("/plugins"));
    queuePlugins.addSearchPath(projectDir);
    queuePlugins.addSearchPath(projectDir + QStringLiteral("/plugins"));
    for (const QString &searchPath : pluginConfig.eventSearchPaths)
        eventPlugins.addSearchPath(QDir(projectDir).absoluteFilePath(searchPath));
    for (const QString &searchPath : pluginConfig.queueSearchPaths)
        queuePlugins.addSearchPath(QDir(projectDir).absoluteFilePath(searchPath));
    for (const QString &pluginId : pluginConfig.eventPlugins) {
        QString pluginError;
        if (!eventPlugins.loadById(pluginId, &pluginError)) {
            if (error) *error = pluginError;
            emit logMessage(3, QStringLiteral("事件插件加载失败: ") + pluginError);
            return false;
        }
    }
    for (const QString &pluginId : pluginConfig.queuePlugins) {
        QString pluginError;
        if (!queuePlugins.loadById(pluginId, &pluginError)) {
            if (error) *error = pluginError;
            emit logMessage(3, QStringLiteral("队列插件加载失败: ") + pluginError);
            return false;
        }
    }
    if (!pluginConfig.eventPlugins.isEmpty())
        emit logMessage(1, QStringLiteral("已加载事件插件: ")
                               + pluginConfig.eventPlugins.join(QStringLiteral(", ")));
    if (!pluginConfig.queuePlugins.isEmpty())
        emit logMessage(1, QStringLiteral("已加载队列插件: ")
                               + pluginConfig.queuePlugins.join(QStringLiteral(", ")));

    QStringList skippedQueues;
    auto project = ProjectSerializer::load(path, error, &skippedQueues);
    if (!project) {
        emit logMessage(3, QStringLiteral("项目加载失败: ")
                               + (error && !error->isEmpty() ? *error : QStringLiteral("未知原因")));
        return false;
    }
    clearRuntime();

    m_project = std::move(project);
    m_project->meta.configFile = QFileInfo(path).absoluteFilePath();
    // 加载已有项目时同样按 schema 补齐缺失的属性（已有值不覆盖）：
    // json 里没写的字段在属性页与项目卡片上才不会是空的。
    m_project->applyPropertyDefaults();
    m_clock.setDurationMs(m_project->meta.durationMs);
    m_clock.stop();
    m_clock.seek(0); // 加载项目配置文件时时间回到 0
    // 项目的内部定时器以全局时钟为时间来源：开始/停止/时间信号由项目统一分发。
    m_project->bindClock(&m_clock);
    connectProjectSignals(m_project.get());

    TimelineConfig timelineConfig = m_project->timeline;
    timelineConfig.durationMs = m_project->meta.durationMs;
    m_timeline.setConfig(timelineConfig);
    m_timeline.setCurrentMs(m_clock.currentMs());

    PointTablePluginManager &pluginManager = PointTablePluginManager::instance();
    pluginManager.addSearchPath(projectDir);
    pluginManager.addSearchPath(projectDir + QStringLiteral("/plugins"));
    for (const QString &searchPath : m_project->plugins.pointTableSearchPaths)
        pluginManager.addSearchPath(QDir(projectDir).absoluteFilePath(searchPath));

    // 网关声明的点表插件按 id / 路径预加载，使项目文件自带插件依赖信息。
    for (const GatewaySpec &spec : m_project->gateways) {
        for (const QString &pluginId : spec.pointTablePlugins) {
            QString pluginError;
            if (!pluginManager.loadById(pluginId, &pluginError)) {
                if (error) *error = pluginError;
                emit logMessage(3, QStringLiteral("点表插件加载失败: ") + pluginError);
                return false;
            }
        }
    }

    const QHash<QString, ControlPointTable> methodTables =
        EventMethodRegistry::instance().buildAllMethodPointTables();
    for (const GatewaySpec &spec : m_project->gateways) {
        QString gatewayError;
        auto gateway = createRuntimeGateway(spec, &methodTables, &gatewayError);
        if (!gateway) {
            if (error) *error = gatewayError;
            emit logMessage(3, gatewayError);
            return false;
        }
        m_gateways.append(gateway.get());
        m_ownedGateways.push_back(std::move(gateway));
        emit logMessage(1, QStringLiteral("网关已就绪: %1（%2，从机地址 %3）")
                               .arg(spec.name.isEmpty() ? spec.id : spec.name, spec.protocol)
                               .arg(spec.table.slaveId));
    }

    for (auto &queue : m_project->queues) {
        auto runtime = std::make_unique<QueueRuntime>(std::move(queue), m_project.get(), this);
        const QString queueId = runtime->queue()->id();
        connect(runtime.get(), &QueueRuntime::eventTriggered, this,
                [this, queueId](const QString &eventId, const EventPayload &payload) {
                    dispatchEvent(queueId, eventId, payload);
                });
        m_runtimes.push_back(std::move(runtime));
    }
    m_project->queues.clear(); // 队列所有权已转移到运行时
    syncShowWindowToQueues();
    {
        // 统一协议：所有事件都用程序配置指定的方法，不各用各的。
        const QString protocolMethod = EventMethodRegistry::instance().eventProtocol();
        for (const auto &runtime : m_runtimes) {
            for (IEvent *event : runtime->queue()->events()) {
                EventPayload payload = event->payload();
                payload.method = protocolMethod;
                payload.methodSlot = EventMethodRegistry::instance()
                                         .slotOf(event->typeId(), protocolMethod);
                event->setPayload(payload);
            }
        }
        int eventCount = 0;
        for (const auto &runtime : m_runtimes)
            eventCount += runtime->queue()->events().size();
        emit logMessage(1, QStringLiteral("项目已加载: 队列 %1 条，事件 %2 个，网关 %3 个")
                               .arg(m_runtimes.size()).arg(eventCount).arg(m_gateways.size()));
    }

    // 部分队列类型来自未安装的插件：跳过它们的告警要让用户看到，
    // 否则项目能打开但少了几条轨道，容易被误认为"保存时没写进去"。
    for (const QString &warning : skippedQueues)
        emit logMessage(2, warning);

    // 热备参数来自程序配置文件（与项目无关）：加载项目不再改动监听状态。
    if (m_project->redundancy.enabled && !m_settings.redundancy.enabled) {
        emit logMessage(2, QStringLiteral("项目里开启了热备，但程序配置未开启，请在「热备设置」中开启"));
    }
    // 心跳里带上项目标识：对端能看到两台机器跑的是不是同一个项目。
    updateRedundancyLocalState();

    emit statusChanged();
    return true;
}

QList<IQueue *> ShowApplication::queues() const
{
    QList<IQueue *> result;
    for (const auto &runtime : m_runtimes) {
        if (runtime && runtime->queue())
            result.append(runtime->queue());
    }
    return result;
}

IQueue *ShowApplication::findQueueObject(const QString &queueId) const
{
    for (const auto &runtime : m_runtimes) {
        if (runtime && runtime->queue() && runtime->queue()->id() == queueId)
            return runtime->queue();
    }
    return nullptr;
}

bool ShowApplication::newProject(const QString &name, QString *error)
{
    stopShow();
    clearRuntime();

    auto project = std::make_unique<Project>();
    project->meta.id = QStringLiteral("new-project");
    project->meta.name = name.trimmed().isEmpty() ? QStringLiteral("新建项目") : name.trimmed();
    project->meta.durationMs = 86400000;
    project->timeline.durationMs = project->meta.durationMs;
    // 新建项目即视为创建：创建时间从这一刻起算，之后保存只刷新更新时间。
    project->meta.createdTime = nowSeconds();
    project->meta.updatedTime = project->meta.createdTime;
    // 所有属性按 schema 填默认值：属性页与项目卡片一打开就有值可改。
    project->applyPropertyDefaults();

    GatewaySpec gateway;
    gateway.id = QStringLiteral("gw-local");
    gateway.name = QStringLiteral("本地网关");
    gateway.enabled = true;
    gateway.protocol = QStringLiteral("Modbus TCP");
    project->gateways.append(gateway);

    m_project = std::move(project);
    m_clock.setDurationMs(m_project->meta.durationMs);
    m_clock.stop();
    m_clock.seek(0);
    // 项目的内部定时器以全局时钟为时间来源：开始/停止/时间信号由项目统一分发。
    m_project->bindClock(&m_clock);
    connectProjectSignals(m_project.get());
    syncShowWindowToQueues();
    m_timeline.setConfig(m_project->timeline);
    m_timeline.setCurrentMs(0);
    // 网关归属项目：同步创建运行时网关实例，供事件下发使用。
    if (!m_project->gateways.isEmpty()) {
        auto gateway = std::make_unique<ModbusGateway>(this);
        gateway->applySpec(m_project->gateways.first());
        gateway->open();
        m_gateways.append(gateway.get());
        m_ownedGateways.push_back(std::move(gateway));
    }
    emit statusChanged();
    emit logMessage(1, QStringLiteral("已新建项目: ") + m_project->meta.name);
    updateRedundancyLocalState();
    Q_UNUSED(error)
    return true;
}

void ShowApplication::closeProject()
{
    // 关闭项目：先停演，再清掉队列运行时与网关，项目本身（属性与队列）一并丢掉，
    // 回到「未打开项目」的状态。
    stopShow();
    clearRuntime();
    m_project.reset();
    m_clock.stop();
    m_clock.seek(0);
    m_timeline.setCurrentMs(0);
    updateRedundancyLocalState();
    emit statusChanged();
    emit logMessage(1, QStringLiteral("已关闭项目"));
}

bool ShowApplication::addQueue(std::unique_ptr<IQueue> queue, QString *error)
{
    if (!m_project) {
        if (error) *error = QStringLiteral("没有可编辑的项目");
        return false;
    }
    if (m_showRunning) {
        if (error) *error = QStringLiteral("演出运行中不能修改队列结构");
        return false;
    }
    if (!queue || queue->id().isEmpty()) {
        if (error) *error = QStringLiteral("队列缺少 id");
        return false;
    }
    if (findQueueObject(queue->id()) || m_project->findQueue(queue->id())) {
        if (error) *error = QStringLiteral("队列 id 重复: ") + queue->id();
        return false;
    }
    // 队列与网关已脱钩：新增队列不检查网关，是否可用在运行期（事件下发时）判断。
    m_runtimes.push_back(std::make_unique<QueueRuntime>(std::move(queue), m_project.get(), this));
    syncShowWindowToQueues();
    emit statusChanged();
    return true;
}

bool ShowApplication::removeQueue(const QString &queueId, QString *error)
{
    if (m_showRunning) {
        if (error) *error = QStringLiteral("演出运行中不能修改队列结构");
        return false;
    }
    for (auto it = m_runtimes.begin(); it != m_runtimes.end(); ++it) {
        if (*it && (*it)->queue() && (*it)->queue()->id() == queueId) {
            m_runtimes.erase(it);
            emit statusChanged();
            return true;
        }
    }
    if (error) *error = QStringLiteral("队列不存在: ") + queueId;
    return false;
}

bool ShowApplication::moveQueue(const QString &queueId, int delta, QString *error)
{
    if (m_showRunning) {
        if (error) *error = QStringLiteral("演出运行中不能调整队列顺序");
        return false;
    }
    for (int i = 0; i < static_cast<int>(m_runtimes.size()); ++i) {
        if (!m_runtimes[i] || !m_runtimes[i]->queue()
            || m_runtimes[i]->queue()->id() != queueId) {
            continue;
        }
        const int target = qBound(0, i + delta, static_cast<int>(m_runtimes.size()) - 1);
        if (target == i)
            return true;
        std::swap(m_runtimes[i], m_runtimes[target]);
        emit statusChanged();
        return true;
    }
    if (error) *error = QStringLiteral("队列不存在: ") + queueId;
    return false;
}

bool ShowApplication::saveProject(const QString &path, QString *error)
{
    if (!m_project) {
        if (error) *error = QStringLiteral("没有可保存的项目");
        return false;
    }

    // 每次保存都刷新「更新时间」；「创建时间」只在项目首次落盘时确定，之后不再变。
    m_project->meta.updatedTime = nowSeconds();
    if (!m_project->meta.createdTime.isValid())
        m_project->meta.createdTime = m_project->meta.updatedTime;

    // 队列所有权已转移到 QueueRuntime；保存时从运行时导回 JSON，避免保存到空列表。
    QJsonObject obj = m_project->toJson();
    QJsonObject timelineObj = m_timeline.config().toJson();
    timelineObj.insert(QStringLiteral("durationMs"), static_cast<qint64>(m_project->meta.durationMs));
    obj.insert(QStringLiteral("timeline"), timelineObj);
    QJsonArray queues;
    for (const auto &runtime : m_runtimes) {
        if (runtime && runtime->queue())
            queues.append(runtime->queue()->toJson());
    }
    obj.insert(QStringLiteral("queues"), queues);

    // 项目文件是加密格式：JSON 明文加密后落盘，别的工具打不开。
    const QByteArray plain = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    const QByteArray encrypted = ls::encryptProjectData(plain);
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

bool ShowApplication::startControl(const QString &url, QString *error)
{
    if (url.trimmed().isEmpty())
        return true;
    bool ok = false;
    const Endpoint endpoint = parseEndpoint(url, &ok);
    if (!ok) {
        if (error) *error = QStringLiteral("控制地址无效: ") + url;
        return false;
    }
    const QString host = endpoint.host.isEmpty() ? QStringLiteral("0.0.0.0") : endpoint.host;

    std::unique_ptr<IControlServer> server;
    if (endpoint.protocol == QStringLiteral("tcp")) {
        auto tcp = std::make_unique<TcpControlServer>(this);
        tcp->configure(host, endpoint.port);
        server = std::move(tcp);
    } else if (endpoint.protocol == QStringLiteral("udp")) {
        auto udp = std::make_unique<UdpControlServer>(this);
        udp->configure(host, endpoint.port);
        server = std::move(udp);
    } else if (endpoint.protocol == QStringLiteral("ws") || endpoint.protocol == QStringLiteral("websocket")) {
        auto ws = std::make_unique<WsControlServer>(this);
        ws->configure(host, endpoint.port);
        server = std::move(ws);
    } else {
        if (error) *error = QStringLiteral("不支持的控制协议: ") + endpoint.protocol;
        return false;
    }

    if (!server->start()) {
        if (error) *error = QStringLiteral("控制服务启动失败: ") + url;
        return false;
    }
    connect(server.get(), &IControlServer::requestReceived, this, &ShowApplication::onControlRequest);
    m_controlServers.push_back(std::move(server));
    return true;
}

void ShowApplication::stopControl()
{
    for (auto &server : m_controlServers) {
        server->stop();
        server.reset();
    }
    m_controlServers.clear();
}

void ShowApplication::startShow()
{
    if (!m_project || m_showRunning)
        return;
    // 开演前把当前时间对齐到表演开始时间（相对码 0）：
    // 只有当前时间与表演时间一致，进度才从表演开始时间开始跑，
    // 红箭头也正好落在表演开始时间处。
    // 暂停后继续（时钟处于 Paused）保留当前位置，不回退到开头。
    if (m_clock.state() == ClockState::Stopped) {
        m_clock.seek(0);
        m_project->syncTime(0);
        m_timeline.setCurrentMs(0);
    }
    // 队列线程先就绪，再由项目的开始信号统一下发，保证所有当前队列都收到。
    for (auto &runtime : m_runtimes)
        runtime->start();
    m_clock.start();
    m_showRunning = true;
    m_project->startTimer(); // → showStarted / timeTick：分发给时间轴与所有队列
    updateRedundancyLocalState();
    emit statusChanged();
    emit logMessage(1, QStringLiteral("演出已开始"));
    // 运行期检查：没有可用网关时事件无法下发，此处提示但不阻止演出。
    if (!resolveGateway())
        emit logMessage(2, QStringLiteral("项目没有可用网关，事件将无法下发"));
}

void ShowApplication::stopShow()
{
    if (!m_showRunning)
        return;
    m_clock.stop();
    if (m_project)
        m_project->stopTimer(); // → showStopped：分发给时间轴与所有队列
    for (auto &runtime : m_runtimes)
        runtime->stop();
    m_showRunning = false;
    updateRedundancyLocalState();
    emit statusChanged();
    emit logMessage(1, QStringLiteral("演出已停止"));
}

void ShowApplication::pauseShow()
{
    if (!m_showRunning)
        return;
    m_clock.pause();
    if (m_project)
        m_project->stopTimer(); // → showStopped：分发给时间轴与所有队列
    for (auto &runtime : m_runtimes)
        runtime->stop();
    m_showRunning = false;
    updateRedundancyLocalState();
    emit statusChanged();
    emit logMessage(1, QStringLiteral("演出已暂停，当前时间保留"));
}

void ShowApplication::seek(qint64 ms)
{
    m_clock.seek(ms);
    const qint64 nowMs = m_clock.currentMs();
    // 时间跳变不算推进：项目重新对齐基准，时间轴同步到该时刻。
    if (m_project)
        m_project->syncTime(nowMs);
    m_timeline.setCurrentMs(nowMs);
    emit statusChanged();
}

void ShowApplication::setQueueEnabled(const QString &queueId, bool enabled)
{
    IQueue *queue = findQueueObject(queueId);
    if (!queue)
        return;
    if (queue->thread() == QThread::currentThread()) {
        queue->setEnabled(enabled);
        return;
    }
    // 队列对象在独立线程中运行，必须把切换投递到该线程执行。
    QMetaObject::invokeMethod(queue, "setEnabled", Qt::QueuedConnection, Q_ARG(bool, enabled));
}

void ShowApplication::setQueueName(const QString &queueId, const QString &name)
{
    IQueue *queue = findQueueObject(queueId);
    if (!queue || name.trimmed().isEmpty())
        return;
    queue->setName(name.trimmed());
    emit statusChanged();
}

void ShowApplication::setProjectName(const QString &name)
{
    if (!m_project || m_project->meta.name == name)
        return;
    m_project->setPropertyValue(QStringLiteral("name"), name);
    emit statusChanged();
}

void ShowApplication::setProjectTimeFormat(const QString &format)
{
    if (!m_project)
        return;
    const QString value = format.trimmed().toLower();
    if (value != QStringLiteral("24h") && value != QStringLiteral("12h"))
        return;
    if (m_project->meta.timeFormat == value)
        return;
    m_project->setPropertyValue(QStringLiteral("timeFormat"), value);
    emit statusChanged();
}

void ShowApplication::setProjectShowTimes(qint64 startMs, qint64 endMs)
{
    if (!m_project)
        return;
    if (m_project->meta.showStartMs == startMs && m_project->meta.showEndMs == endMs)
        return;
    const qint64 oldStartMs = m_project->meta.showStartMs;
    m_project->meta.showStartMs = startMs;
    m_project->meta.showEndMs = endMs;
    // 表演开始时间从「未设置」变成具体时刻时，之前按 24 小时轴摆放的事件
    // 要换算成相对演出起点的码：事件在轴上的位置保持不变，
    // 否则会被算到表演区间之外（灰显，也触发不了）。
    if (oldStartMs < 0 && startMs >= 0)
        shiftEventTimesToShowStart(startMs);
    syncShowWindowToQueues();
    emit statusChanged();
}

void ShowApplication::shiftEventTimesToShowStart(qint64 startMs)
{
    if (!m_project || startMs <= 0)
        return;
    bool changed = false;
    // 队列加载后已移入运行时，这里改的是运行时队列里的事件。
    for (auto &runtime : m_runtimes) {
        IQueue *queue = runtime ? runtime->queue() : nullptr;
        if (!queue)
            continue;
        const QList<IEvent *> events = queue->events();
        for (IEvent *event : events) {
            if (!event)
                continue;
            // 原时间是绝对时刻（未设表演开始时间时事件按 24 小时轴摆放）。
            const qint64 relative = qMax<qint64>(0, event->triggerTimeMs() - startMs);
            if (relative != event->triggerTimeMs()) {
                event->setTriggerTimeMs(relative);
                changed = true;
            }
        }
    }
    if (changed)
        emit logMessage(1, QStringLiteral("表演开始时间已设置，事件时间换算为相对演出起点"));
}

void ShowApplication::setProjectProperties(const QVariantMap &changes)
{
    if (!m_project)
        return;
    bool changed = false;
    // 表演开始时间改动前先记住旧值：事件时间要跟着换算。
    const qint64 oldShowStartMs = m_project->meta.showStartMs;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const QString key = it.key();
        const QString value = it.value().toString();
        // 创建时间/更新时间由系统维护，属性页改不动。
        if (Project::isReadonlyProperty(key))
            continue;
        if (m_project->propertyValue(key) == value)
            continue;
        m_project->setPropertyValue(key, value);
        changed = true;
    }
    if (changed) {
        // 表演开始时间从「未设置」变成具体时刻：之前按 24 小时轴摆放的事件
        // 换算成相对演出起点的码，位置不变，也不会被算到表演区间之外。
        const qint64 newShowStartMs = m_project->meta.showStartMs;
        if (oldShowStartMs < 0 && newShowStartMs >= 0)
            shiftEventTimesToShowStart(newShowStartMs);
        // 打开「事件限制在表演时间内」：已有事件一并拉回表演区间。
        if (m_project->meta.constrainEventsToShowWindow)
            clampEventTimesToShowWindow();
        syncShowWindowToQueues();
        emit statusChanged();
    }
}

void ShowApplication::clampEventTimesToShowWindow()
{
    if (!m_project)
        return;
    const qint64 startMs = m_project->meta.showStartMs;
    const qint64 endMs = m_project->meta.showEndMs;
    if (startMs < 0 || endMs <= startMs)
        return; // 表演区间没设好：不约束
    const qint64 span = endMs - startMs;
    bool changed = false;
    for (auto &runtime : m_runtimes) {
        IQueue *queue = runtime ? runtime->queue() : nullptr;
        if (!queue)
            continue;
        const QList<IEvent *> events = queue->events();
        for (IEvent *event : events) {
            if (!event)
                continue;
            const qint64 relative = qBound<qint64>(0, event->triggerTimeMs(), span);
            if (relative != event->triggerTimeMs()) {
                event->setTriggerTimeMs(relative);
                changed = true;
            }
        }
    }
    if (changed)
        emit logMessage(1, QStringLiteral("事件已限制在表演时间范围内"));
}

void ShowApplication::setProjectUi(const UiVisualSpec &spec)
{
    if (!m_project)
        return;
    m_project->setUiSpec(spec);
    emit statusChanged();
}

void ShowApplication::dispatchEvent(const QString &queueId, const QString &eventId, const EventPayload &payload)
{
    // 从机不下发指令：等主机切换后再发。
    if (m_settings.redundancy.enabled && !m_redundancy.isMaster()) {
        emit logMessage(2, QStringLiteral("备机不发送指令: ") + eventId);
        return;
    }

    // 队列与网关已脱钩：网关统一由项目对象持有，此处按项目解析。
    IQueue *queue = findQueueObject(queueId);
    // 队列关联了网关就用该网关发送；没关联则用项目默认网关。
    IGateway *gateway = resolveGateway(queue);
    if (!gateway) {
        emit logMessage(3, QStringLiteral("事件 %1 找不到可用网关").arg(eventId));
        return;
    }

    const ControlPointTable *table = nullptr;
    if (auto *modbus = qobject_cast<ModbusGateway *>(gateway))
        table = modbus->pointTable();

    EventMethodExecutor executor(gateway, table);
    const EventExecutionResult execution = executor.execute(queue ? queue->typeId() : QString(), payload);
    for (const CommandResult &result : execution.commands)
        emit eventDispatched(eventId, result);

    if (execution.code == Ok) {
        emit logMessage(1, QStringLiteral("事件 %1 已下发至 %2（%3 条指令）")
                               .arg(eventId, gateway->id()).arg(execution.commands.size()));
        return;
    }
    emit logMessage(3, QStringLiteral("事件 %1 下发失败: %2")
                           .arg(eventId, QString::fromUtf8(errorText(execution.code))));
}

IGateway *ShowApplication::resolveGateway(const IQueue *queue) const
{
    if (m_gateways.isEmpty())
        return nullptr;
    // 网关归属项目：队列关联了网关就用它；否则取项目内第一个启用的网关，
    // 再退化为项目第一个网关。
    QString preferredId;
    if (queue && !queue->gatewayId().isEmpty())
        preferredId = queue->gatewayId();
    if (preferredId.isEmpty() && m_project) {
        for (const GatewaySpec &spec : m_project->gateways) {
            if (spec.enabled) {
                preferredId = spec.id;
                break;
            }
        }
        if (preferredId.isEmpty() && !m_project->gateways.isEmpty())
            preferredId = m_project->gateways.first().id;
    }
    if (!preferredId.isEmpty()) {
        for (IGateway *candidate : m_gateways) {
            if (candidate && candidate->id() == preferredId)
                return candidate;
        }
    }
    // 运行时兜底：第一个启用的网关。
    for (IGateway *candidate : m_gateways) {
        if (candidate && candidate->isEnabled())
            return candidate;
    }
    return m_gateways.first();
}

ControlResponse ShowApplication::handleControl(const ControlRequest &request)
{
    ControlResponse response;
    response.seq = request.seq;
    const QString &type = request.type;
    if (type == QStringLiteral("start")) {
        startShow();
    } else if (type == QStringLiteral("stop")) {
        stopShow();
    } else if (type == QStringLiteral("pause")) {
        m_clock.pause();
    } else if (type == QStringLiteral("seek")) {
        seek(request.data.value(QStringLiteral("ms")).toLongLong());
    } else if (type == QStringLiteral("syncTime")) {
        const qint64 ms = request.data.value(QStringLiteral("ms")).toLongLong();
        m_clock.applyExternalTime(ms);
        // 外部同步是一次时间跳变：项目重新对齐基准，时间轴同步到该时刻。
        const qint64 nowMs = m_clock.currentMs();
        if (m_project)
            m_project->syncTime(nowMs);
        m_timeline.setCurrentMs(nowMs);
    } else if (type == QStringLiteral("loadProject")) {
        QString error;
        if (!loadProject(request.data.value(QStringLiteral("path")).toString(), &error)) {
            response.code = ErrProjectInvalid;
            response.data.insert(QStringLiteral("error"), error);
        }
    } else if (type == QStringLiteral("status")) {
        response.data.insert(QStringLiteral("state"), clockStateToString(m_clock.state()));
        response.data.insert(QStringLiteral("timeMs"), m_clock.currentMs());
        response.data.insert(QStringLiteral("durationMs"), m_clock.durationMs());
        response.data.insert(QStringLiteral("showRunning"), m_showRunning);
        response.data.insert(QStringLiteral("role"),
                             m_redundancy.isMaster() ? QStringLiteral("master") : QStringLiteral("standby"));
        response.data.insert(QStringLiteral("project"), m_project ? m_project->meta.name : QString());
        response.data.insert(QStringLiteral("timelineMode"),
                             timelineModeToString(m_timeline.mode()));
        response.data.insert(QStringLiteral("progressRatio"), m_timeline.snapshot().progressRatio);
    } else {
        response.code = ErrControlBadCommand;
        response.data.insert(QStringLiteral("error"), QStringLiteral("未知命令: ") + type);
    }
    return response;
}

void ShowApplication::onControlRequest(const ControlRequest &request)
{
    const ControlResponse response = handleControl(request);
    if (auto *server = qobject_cast<IControlServer *>(sender()))
        server->reply(response);
}

void ShowApplication::onPeerHeartbeat(const QByteArray &line)
{
    m_redundancy.onPeerHeartbeat(line);
}

} // namespace ls
