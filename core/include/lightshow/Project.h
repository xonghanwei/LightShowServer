#ifndef LS_PROJECT_H
#define LS_PROJECT_H

#include "Clock.h"
#include "Gateway.h"
#include "Interfaces.h"
#include "Timeline.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>
#include <vector>

namespace ls {

struct ProjectMeta {
    QString id;
    QString name;
    QString timeFormat = QStringLiteral("24h"); // 时间制：24h / 12h
    QDateTime createdTime;                       // 项目文件创建时间（首次落盘时确定，之后不变）
    QDateTime updatedTime;                       // 项目文件更新时间（每次保存刷新）
    QString configFile;                         // 项目配置文件路径（加载后可复原队列与时间）
    qint64 durationMs = 86400000; // 24h
    qint64 showStartMs = -1;     // 开始表演时间（当日 0 点起的毫秒，-1 表示未设置）
    qint64 showEndMs = -1;       // 结束表演时间（同上）
    /** 事件是否必须落在表演时间范围内：默认不约束，事件可在 24 小时轴上自由摆放。 */
    bool constrainEventsToShowWindow = false;
    /** 属性 schema 中未映射到上面固定字段的属性（key → 文本值）。 */
    QMap<QString, QString> extraProperties;
};

struct ClockConfigData {
    QString source = QStringLiteral("internal");
    bool externalSync = false;
};

/** 插件配置：项目级搜索路径与要加载的插件 id；网关再选择具体点表插件。 */
struct PluginConfigData {
    QStringList pointTableSearchPaths;
    QStringList eventSearchPaths;
    QStringList queueSearchPaths;
    QStringList eventPlugins;   // 事件插件 id 或文件路径，按声明顺序加载
    QStringList queuePlugins;   // 队列插件 id 或文件路径，按声明顺序加载
};

struct RedundancyConfigData {
    bool enabled = false;
    QString nodeId;
    int priority = 1;
    QString peer;
};

/** 项目内部定时器默认间隔（毫秒）：与全局时钟的节拍一致。 */
constexpr int kProjectTimerIntervalMs = 10;

/** 项目聚合：元数据 + 时钟配置 + 网关 + 队列 + 热备配置。 */
class Project : public QObject, public IUiElement {
    Q_OBJECT
public:
    explicit Project(QObject *parent = nullptr);
    Project(const Project &) = delete;
    Project &operator=(const Project &) = delete;

    /** 项目 UI 接口：与队列/事件同构的可视属性。 */
    UiVisualSpec uiSpec() const override { return ui; }
    void setUiSpec(const UiVisualSpec &spec) override;
    UiVisualSpec uiSnapshot() const override;

    ProjectMeta meta;
    ClockConfigData clock;
    TimelineConfig timeline;
    PluginConfigData plugins;
    RedundancyConfigData redundancy;
    QList<GatewaySpec> gateways;
    std::vector<std::unique_ptr<IQueue>> queues;
    UiVisualSpec ui;                              // 项目卡片的可视属性

    IQueue *findQueue(const QString &id) const;
    const GatewaySpec *findGateway(const QString &id) const;

    QJsonObject toJson() const;
    // skipped 记录因类型未注册而无法还原的队列（项目本身仍可用，不因此整体加载失败）。
    static std::unique_ptr<Project> fromJson(const QJsonObject &obj, QString *error = nullptr,
                                             QStringList *skipped = nullptr);

    /**
     * 项目属性页 schema：新建/编辑项目的属性页按它动态生成。
     * 字段只包含项目自身的属性（不含 UI 接口属性）。
     * 每个字段带默认值：新建项目时所有属性都有初值。
     */
    static QJsonObject propertySchema();

    /**
     * 按属性 schema 的默认值填充项目属性：新建项目后所有属性都有初值，
     * 已经有值的字段不会被覆盖。
     */
    void applyPropertyDefaults();

    /** 读取属性值（key 与属性 schema 一致）。 */
    QString propertyValue(const QString &key) const;

    /** 写入属性值（key 与属性 schema 一致）；schema 里新增的普通属性直接存文本。 */
    void setPropertyValue(const QString &key, const QString &value);

    /**
     * 只读属性（创建时间、更新时间）：由系统维护，属性页只显示不能改。
     */
    static bool isReadonlyProperty(const QString &key);

    // ---- 项目内部定时器 ------------------------------------------------
    /** 定时器间隔（毫秒）。 */
    int timerIntervalMs() const { return m_timer.interval(); }
    void setTimerIntervalMs(int ms);

    /**
     * 绑定时间来源：定时器按间隔采样该来源的当前演出时间。
     * 不绑定时项目用自己的内部计时（单调计时，与内置时钟同语义）。
     */
    void bindClock(ClockController *controller);
    ClockController *clockController() const { return m_clock; }

    /**
     * 时间被外部改动（seek / 外部同步）后重新对齐：
     * 跳变不算时间推进，避免把跳过的时间段当成正常推进。
     */
    void syncTime(qint64 ms);

    /** 开始项目定时器：发出 showStarted，随后按间隔发出 timeTick。 */
    void startTimer();
    /** 停止项目定时器：发出 showStopped。 */
    void stopTimer();
    bool timerRunning() const { return m_timer.isActive(); }

    /** 项目当前演出时间（毫秒）。 */
    qint64 currentMs() const;

signals:
    /** 演出开始：分发给时间轴与所有当前队列。 */
    void showStarted();
    /** 演出停止：分发给时间轴与所有当前队列。 */
    void showStopped();
    /** 时间推进：分发给时间轴与所有当前队列。 */
    void timeTick(qint64 nowMs, qint64 prevMs);

private slots:
    void onTimeout();

private:
    /** 未绑定时钟时，项目自己累计的演出时间。 */
    qint64 ownCurrentMs() const;

    QTimer m_timer;
    QElapsedTimer m_elapsed;
    ClockController *m_clock = nullptr;
    qint64 m_offsetMs = 0;
    qint64 m_prevMs = 0;
};

/** 项目文件读写：版本校验、类型白名单校验、错误报告。 */
class ProjectSerializer {
public:
    static bool save(const QString &path, const Project &project, QString *error = nullptr);
    static std::unique_ptr<Project> load(const QString &path, QString *error = nullptr,
                                         QStringList *skipped = nullptr);

    /**
     * 两阶段加载的第一步：只读取 plugins 段。
     * 队列/事件类型可能来自插件，必须先加载插件再反序列化队列。
     */
    static bool loadPluginConfig(const QString &path, PluginConfigData *config,
                                 QString *error = nullptr);
};

} // namespace ls

#endif // LS_PROJECT_H
