#ifndef LS_UIVIEWMODEL_H
#define LS_UIVIEWMODEL_H

#include "lightshow/Application.h"
#include "lightshow/Timeline.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

/** QML 专用视图模型：UI 只读取快照并调用命令，不直接访问领域对象内部。 */
class UiViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString projectName READ projectName NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool running READ running NOTIFY statusChanged)
    Q_PROPERTY(QVariantMap timeline READ timeline NOTIFY timelineChanged)
    Q_PROPERTY(QVariantMap projectInfo READ projectInfo NOTIFY projectInfoChanged)
    /** 是否已加载项目：没有项目时卡片上的按钮全部禁用。 */
    Q_PROPERTY(bool hasProject READ hasProject NOTIFY projectInfoChanged)
    /** 表演开始时间（当天 0 点起的毫秒，-1 表示未设置）：时间轴上的绝对起点。 */
    Q_PROPERTY(qint64 showStartMs READ showStartMs NOTIFY projectInfoChanged)
    /** 表演结束时间（当天 0 点起的毫秒，-1 表示未设置）：演出区间的终点。 */
    Q_PROPERTY(qint64 showEndMs READ showEndMs NOTIFY projectInfoChanged)
    Q_PROPERTY(QVariantList ticks READ ticks NOTIFY ticksChanged)
    /** 带标签的刻度（与 ticks 分开，界面只为标签创建文本元素）。 */
    Q_PROPERTY(QVariantList tickLabels READ tickLabels NOTIFY ticksChanged)
    Q_PROPERTY(QVariantList queues READ queues NOTIFY queuesChanged)
    Q_PROPERTY(QVariantList palette READ palette NOTIFY paletteChanged)
    /** 缩放倍率范围（最小 1 倍，最大 20 倍），界面滑块按此设置。 */
    Q_PROPERTY(QVariantMap zoomRange READ zoomRange NOTIFY timelineChanged)
    /** 统一协议：程序配置项决定所有事件用哪种协议（Modbus TCP / ArtNet / 通用）。 */
    Q_PROPERTY(QString eventProtocol READ eventProtocol NOTIFY eventProtocolChanged)
    Q_PROPERTY(QStringList logLines READ logLines NOTIFY logChanged)
    /** 结构化日志项：每条含时间、类型、内容（类型名为中文）。 */
    Q_PROPERTY(QVariantList logEntries READ logEntries NOTIFY logChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)

public:
    explicit UiViewModel(QObject *parent = nullptr);
    /**
     * 析构：核心（ShowApplication）析构时还会发信号（停演、状态刷新），
     * 这里先断开连接，避免回调进已经释放的成员。
     */
    ~UiViewModel() override;

    QString projectName() const;
    QString status() const;
    bool running() const;
    QVariantMap timeline() const { return m_timeline; }
    QVariantMap projectInfo() const { return m_projectInfo; }
    bool hasProject() const;
    qint64 showStartMs() const;
    qint64 showEndMs() const;
    QVariantList ticks() const { return m_ticks; }
    QVariantList tickLabels() const { return m_tickLabels; }
    QVariantList queues() const { return m_queues; }
    QVariantList palette() const { return m_palette; }
    QVariantMap zoomRange() const;
    QString eventProtocol() const { return m_eventProtocol; }
    QStringList logLines() const { return m_logLines; }
    QVariantList logEntries() const { return m_logEntries; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE bool openProject(const QString &path);
    Q_INVOKABLE bool saveProject(const QString &path);
    Q_INVOKABLE bool newProject(const QString &name);
    /** 关闭项目：清除当前项目的属性并清空队列。 */
    Q_INVOKABLE void closeProject();

    /** 打开项目文件：接收文件对话框给出的 URL，路径转换与读取都在 C++ 侧完成。 */
    Q_INVOKABLE bool openProjectUrl(const QUrl &url);
    /** 另存项目：接收文件对话框给出的 URL，路径转换与写盘都在 C++ 侧完成。 */
    Q_INVOKABLE bool saveProjectUrl(const QUrl &url);
    /** 新建项目：在指定目录下按文件名保存，路径拼接、.json 后缀与写盘都在 C++ 侧完成。 */
    Q_INVOKABLE bool saveProjectInDirectory(const QString &directory, const QString &fileName);

    /** 文件浏览子窗口：列出目录内容（子目录 + *.json 项目文件）。 */
    Q_INVOKABLE QVariantMap listDirectory(const QString &path) const;
    /** 文件浏览子窗口：可用盘符（用于切换驱动器）。 */
    Q_INVOKABLE QVariantList availableDrives() const;
    /** 文件浏览子窗口的起始目录：配置文件指定的默认目录，没有配置时用当前项目目录。 */
    Q_INVOKABLE QString defaultProjectDirectory() const;
    /** 设置默认项目保存目录（写入程序配置文件）。 */
    Q_INVOKABLE bool setDefaultProjectDirectory(const QString &path);
    /** 设置默认项目保存目录：接收目录对话框给出的 URL，写配置文件在 C++ 侧完成。 */
    Q_INVOKABLE bool setDefaultProjectDirectoryUrl(const QUrl &url);
    /** 程序配置文件路径（可手工编辑）。 */
    Q_INVOKABLE QString configFilePath() const;
    /** 把对话框给的 file:// URL 转成本地路径。 */
    Q_INVOKABLE QString localFilePath(const QUrl &url) const;
    /** 把本地路径转成 file:// URL（供文件对话框使用，避免在 QML 里拼 URL）。 */
    Q_INVOKABLE QUrl localFileUrl(const QString &path) const;
    /** 默认项目保存目录对应的 URL（配置文件 → 当前项目目录 → 用户主目录）。 */
    Q_INVOKABLE QUrl defaultProjectDirectoryUrl() const;
    /** 另存为时的默认文件（项目名.json）的 URL。 */
    Q_INVOKABLE QUrl defaultSaveFileUrl() const;
    /** 当前项目文件路径（打开/保存后更新，用于另存为的默认目录）。 */
    Q_INVOKABLE QString currentProjectPath() const;
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(double ms);

    Q_INVOKABLE bool setZoom(double zoom);
    Q_INVOKABLE bool setTimelineMode(const QString &mode);
    Q_INVOKABLE bool setWindowStartMs(double ms);
    Q_INVOKABLE QStringList timelineModes() const;
    Q_INVOKABLE QString formatTime(double ms) const;
    /** 系统当前时刻：当日 0 点起的毫秒数（墙钟，与演出是否运行无关）。 */
    Q_INVOKABLE double wallClockMs() const;
    /** 系统当前时刻的文本，按项目时间制（12h / 24h）格式化。 */
    Q_INVOKABLE QString formatWallClock() const;
    /** 解析时间文本（HH:mm:ss / 12 小时制）：返回当天 0 点起的毫秒，解析不了返回 -1。 */
    Q_INVOKABLE qint64 parseTimeText(const QString &text) const;

    /** 项目属性页：字段清单（按当前项目的属性 schema 生成）。
     *  用属性而非方法暴露：schema 增加字段时，卡片属性行与属性页都能自动重建。 */
    Q_PROPERTY(QVariantList projectFields READ projectFields NOTIFY projectInfoChanged)
    QVariantList projectFields() const;
    /** 项目属性页：读取单个属性值。 */
    Q_INVOKABLE QVariant projectProperty(const QString &field) const;
    /** 新建项目：按属性 schema 的默认值生成一份属性（"@now" 取当前时间）。 */
    Q_INVOKABLE QVariantMap defaultProjectProperties() const;
    /** 项目属性页：批量写入属性（字段 key 与 projectFields 一致）。 */
    Q_INVOKABLE bool setProjectProperties(const QVariantMap &changes);

    /** 网关配置：读取列表与保存（新增/修改/删除）。 */
    Q_INVOKABLE QVariantList gatewayConfigs() const;
    Q_INVOKABLE bool applyGatewayConfigs(const QVariantList &gateways);

    /** 热备设置（程序级配置，与项目无关）：模式、UDP 监听地址与端口。 */
    Q_INVOKABLE QVariantMap redundancySettings() const;
    Q_INVOKABLE bool setRedundancySettings(const QVariantMap &settings);
    /** 热备当前状态描述（界面显示）。 */
    Q_PROPERTY(QString redundancyStatus READ redundancyStatus NOTIFY statusChanged)
    QString redundancyStatus() const;
    /** 热备配置文件路径（界面显示，方便现场找到配置文件）。 */
    Q_INVOKABLE QString redundancyConfigPath() const;

    /** 队列使能状态：未使能的队列不触发事件。 */
    Q_INVOKABLE bool setQueueEnabled(const QString &queueId, bool enabled);
    /** 队列名称（队列卡片左侧的编辑框）。 */
    Q_INVOKABLE bool setQueueName(const QString &queueId, const QString &name);
    /** 队列颜色。 */
    Q_INVOKABLE bool setQueueColor(const QString &queueId, const QString &color);
    /** 关联网关：队列的事件触发内容发给该项目里的网关；传空=用项目默认网关。 */
    Q_INVOKABLE bool setQueueGateway(const QString &queueId, const QString &gatewayId);
    /** 设置统一协议（写程序配置文件，重启或立即生效）。 */
    Q_INVOKABLE bool setEventProtocol(const QString &protocol);
    /** 自动保存当前项目：改动后延时自动存，程序关闭前也存一次。 */
    Q_INVOKABLE bool autoSaveProject();
    /** 日志文件路径：程序目录下 logs/lightshow-YYYYMMDD.log。 */
    Q_INVOKABLE QString logFilePath() const;
    /** 可用的队列类型：类型注册表里能建队列的类型（事件类型不在其中）。 */
    Q_INVOKABLE QVariantList queueTypeOptions() const;
    /** 队列内的事件列表（供队列属性窗口展示）。 */
    Q_INVOKABLE QVariantList queueEvents(const QString &queueId) const;
    /** 复制队列（含事件），副本追加到末尾，名称加“副本”。 */
    Q_INVOKABLE bool copyQueue(const QString &queueId);
    /** 队列/事件类型的显示名（如 mechanical -> 机械控制）。 */
    Q_INVOKABLE QString typeDisplayName(const QString &typeId) const;

    Q_INVOKABLE bool addQueue(const QString &typeId);
    Q_INVOKABLE bool removeQueue(const QString &queueId);
    Q_INVOKABLE bool moveQueue(const QString &queueId, int delta);
    Q_INVOKABLE bool setQueueWidth(const QString &queueId, double widthPx);

    Q_INVOKABLE bool canAddEvent(const QString &queueId, const QString &typeId) const;
    Q_INVOKABLE bool addEvent(const QString &queueId, const QString &typeId, double timeMs);
    Q_INVOKABLE bool copyEvent(const QString &queueId, const QString &eventId);
    Q_INVOKABLE bool removeEvent(const QString &queueId, const QString &eventId);
    Q_INVOKABLE bool setEventProperties(const QString &queueId, const QString &eventId,
                                        const QVariantMap &changes);
    /**
     * 事件属性页字段清单：按「当前事件」生成——类型 schema 里的自身属性、
     * 事件方法实际用到的属性（方法/方法槽/延时）与事件标识（只读）。
     * 每项含 key/label/type/options，与项目属性页同一套字段结构。
     */
    Q_INVOKABLE QVariantList eventFields(const QString &queueId, const QString &eventId) const;
    Q_INVOKABLE QVariant eventProperty(const QString &queueId, const QString &eventId,
                                       const QString &field) const;

signals:
    void statusChanged();
    void timelineChanged();
    void ticksChanged();
    void projectInfoChanged();
    void queuesChanged();
    void paletteChanged();
    void logChanged();
    void eventProtocolChanged();
    void errorChanged();

private slots:
    void onCoreStatus();
    /** 把一条日志追加写入日志文件。 */
    void writeLogToFile(const QString &line);
    /** 用系统默认程序打开日志文件（现场排查用）。 */
    Q_INVOKABLE void openLogFile();
    /** 读取程序配置里的统一协议。 */
    QString readEventProtocolFromConfig() const;
    /** 把统一协议应用到方法表：所有事件都用这个协议对应的方法。 */
    void applyEventProtocol(const QString &protocol);
    /** 标记项目有改动：稍后自动保存（延时合并，避免频繁写盘）。 */
    void markProjectDirty();
    /** 新项目的默认保存路径：默认目录下同名时自动加序号。 */
    QString defaultProjectPath(const QString &name) const;
    void onCoreLog(int level, const QString &message);
    void onClockTick(qint64 nowMs, qint64 prevMs);
    void onTimelineConfigChanged();
    void onRefreshTimer();

private:
    void refreshAll();
    void refreshTimeline();
    void refreshProjectInfo();
    void refreshQueues();
    void refreshPalette();
    void setError(const QString &message);
    /** 从程序配置文件读默认项目保存目录。 */
    void loadDefaultDirectory();
    QVariantMap eventToMap(ls::IEvent *event, double pixelsPerMinute) const;
    ls::IEvent *findEvent(const QString &queueId, const QString &eventId) const;
    /** 生成事件 id：标准全局唯一 ID（UUID），直接生成，不统计已有事件。 */
    QString uniqueEventId(const QString &cardId) const;
    /** 事件卡片 id：插件按 guid 配置（defaultEventUi 的 id），没配置就用类型 id。 */
    QString cardIdOf(const QString &typeId) const;
    QString uniqueQueueId() const;
    QString uniqueGatewayId(const QHash<QString, ls::GatewaySpec> &existing) const;

    QVariantMap m_timeline;
    QVariantMap m_projectInfo;
    QVariantList m_ticks;
    QVariantList m_tickLabels;   // 带标签的刻度（界面单独绘制文本，避免每个刻度都带文本）
    QVector<ls::TimelineTick> m_tickCache;   // 上一次的刻度，用于判断是否需要重建
    QVariantList m_queues;
    QVariantList m_palette;
    QString m_eventProtocol = QStringLiteral("Modbus TCP");   // 统一协议（程序配置项）
    QStringList m_logLines;
    QVariantList m_logEntries;   // 结构化日志：时间 / 类型 / 内容
    QString m_lastError;
    QTimer m_refreshTimer;
    QElapsedTimer m_lastTimelineRefresh;
    QString m_currentProjectPath;   // 当前项目文件路径（打开/保存后更新）
    QTimer m_autoSaveTimer;         // 自动保存延时：改动后合并写盘
    bool m_projectDirty = false;    // 项目有未保存的改动
    QString m_defaultDirectory;     // 配置文件里的默认项目保存目录
    // 核心放最后声明 → 最先销毁：它析构时（停演等）仍会发信号，
    // 那时上面这些成员都还活着，回调不会碰到已释放的内存。
    ls::ShowApplication m_app;
};

#endif // LS_UIVIEWMODEL_H
