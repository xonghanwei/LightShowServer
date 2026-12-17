#ifndef LS_TIMELINE_H
#define LS_TIMELINE_H

#include "Clock.h"
#include "Common.h"

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

namespace ls {

/** 时间轴一次可见的时间范围。 */
enum class TimelineMode { Hours24, Hours12, Hours6, Hours3, Hours1 };

QString timelineModeToString(TimelineMode mode);
TimelineMode timelineModeFromString(const QString &text, bool *ok = nullptr);
QString timelineModeDisplayName(TimelineMode mode);
qint64 timelineModeSpanMs(TimelineMode mode);

/** 刻度级别：小时 / 分钟 / 秒。 */
enum class TimelineTickLevel { Hour, Minute, Second };
QString timelineTickLevelToString(TimelineTickLevel level);
TimelineTickLevel timelineTickLevelFromString(const QString &text, bool *ok = nullptr);

/** 单级刻度样式：颜色、线宽、长度、标签与最小可绘制间距。 */
struct TimelineTickLevelStyle {
    QColor color = QColor("#333333");
    int widthPx = 1;
    int lengthPx = 8;
    int labelFontSize = 10;
    bool visible = true;
    bool showLabel = false;
    double minSpacingPx = 6.0;

    QJsonObject toJson() const;
    static TimelineTickLevelStyle fromJson(const QJsonObject &obj);
};

/** 时间轴外观样式：背景 + 三级刻度。 */
struct TimelineStyle {
    QColor background = QColor("#FFFFFF");
    TimelineTickLevelStyle hour;
    TimelineTickLevelStyle minute;
    TimelineTickLevelStyle second;

    TimelineStyle()
    {
        // 整点刻度用蓝色，与分钟/秒级的灰色区分开，一眼能看出整点位置。
        hour.color = QColor("#1565C0");
        hour.widthPx = 2;
        hour.lengthPx = 16;
        hour.showLabel = true;
        hour.minSpacingPx = 24.0;
        minute.lengthPx = 10;
        minute.minSpacingPx = 6.0;
        second.color = QColor("#9E9E9E");
        second.lengthPx = 6;
        second.minSpacingPx = 0.5;
    }

    QJsonObject toJson() const;
    static TimelineStyle fromJson(const QJsonObject &obj);
};

/** 时间轴可配置属性（可持久化到项目）。 */
struct TimelineConfig {
    TimelineMode mode = TimelineMode::Hours24;
    TimelineStyle style;
    double zoom = 1.0;                  // 缩放倍率，作用于像素密度
    double basePixelsPerMinute = 2.0;   // zoom=1 时每分钟对应像素
    bool followCurrent = true;          // 当前时间离开可视窗口时自动跟随
    qint64 windowStartMs = 0;           // 可视窗口起点
    qint64 durationMs = 86400000;       // 项目总时长

    QJsonObject toJson() const;
    static TimelineConfig fromJson(const QJsonObject &obj);
};

/** 刻度总量上限：界面需要为每个刻度生成绘制元素，刻度过密时缩放会明显卡顿。 */
constexpr int kMaxTimelineTicks = 3000;

/** 单级刻度上限：避免某一级独占全部额度。 */
constexpr int kMaxTicksPerLevel = 2000;

/**
 * 标签总数上限：界面要为每个标签单独创建文本元素，数量必须受控。
 * 该上限决定标签能细到什么粒度：24 小时视图下 2 分钟标签约 721 个，
 * 再细（1 分钟，1441 个）就会超出预算。
 */
constexpr int kMaxTimelineLabels = 800;

/** 缩放倍率下限：1 表示按基础像素密度显示，不再允许缩小。 */
constexpr double kMinTimelineZoom = 1.0;

/** 缩放倍率上限。 */
constexpr double kMaxTimelineZoom = 20.0;

/** 可被 UI 直接绘制的单个刻度。 */
struct TimelineTick {
    TimelineTickLevel level = TimelineTickLevel::Minute;
    qint64 timeMs = 0;
    QString label;
    double positionPx = 0.0;

    /** 刻度权重：0=秒级（步长自适应 1~30 秒） 1=加粗秒级（步长比秒级更粗） 2=分钟 3=加粗分钟（5 分钟级） 4=小时；同一时刻只保留最高权重。 */
    int weight = 0;
    int lengthPx = 0;                   // 实际绘制长度，已按权重加高
    int widthPx = 1;
};

/** 时间轴只读快照：UI / Web 只消费该结构，不反向操作领域对象。 */
struct TimelineSnapshot {
    TimelineConfig config;
    qint64 currentMs = 0;
    qint64 progressMs = 0;              // 当前时间在可视窗口内的位置（ms）
    double progressRatio = 0.0;         // 0~1，进度条位置
    double pixelsPerMinute = 2.0;       // 含 zoom 的实际像素密度
    double contentWidthPx = 0.0;        // 可视窗口宽度
    QVector<TimelineTick> ticks;
};

/**
 * 时间轴抽象层：属性、时钟同步、绘制数据计算均通过接口暴露。
 */
class ITimeline : public QObject {
    Q_OBJECT
public:
    explicit ITimeline(QObject *parent = nullptr) : QObject(parent) {}
    ~ITimeline() override = default;

    virtual TimelineConfig config() const = 0;
    virtual void setConfig(const TimelineConfig &config) = 0;
    virtual TimelineMode mode() const = 0;
    virtual void setMode(TimelineMode mode) = 0;
    virtual TimelineStyle style() const = 0;
    virtual void setStyle(const TimelineStyle &style) = 0;
    virtual double zoom() const = 0;
    virtual void setZoom(double zoom) = 0;
    virtual double basePixelsPerMinute() const = 0;
    virtual void setBasePixelsPerMinute(double pixelsPerMinute) = 0;
    virtual bool followCurrent() const = 0;
    virtual void setFollowCurrent(bool follow) = 0;
    virtual qint64 durationMs() const = 0;
    virtual void setDurationMs(qint64 ms) = 0;
    virtual qint64 windowStartMs() const = 0;
    virtual void setWindowStartMs(qint64 ms) = 0;
    virtual qint64 currentMs() const = 0;
    virtual void setCurrentMs(qint64 ms) = 0;

    virtual TimelineSnapshot snapshot() const = 0;

signals:
    void configChanged();
    void modeChanged(ls::TimelineMode mode);
    void styleChanged();
    void zoomChanged(double zoom);
    void windowChanged(qint64 startMs);
    void currentTimeChanged(qint64 currentMs);
    void progressChanged(double ratio);
};

/** 时间轴默认实现：纯领域模型，不依赖任何 UI 模块。 */
class TimelineModel : public ITimeline {
    Q_OBJECT
public:
    explicit TimelineModel(QObject *parent = nullptr);

    TimelineConfig config() const override { return m_config; }
    void setConfig(const TimelineConfig &config) override;
    TimelineMode mode() const override { return m_config.mode; }
    void setMode(TimelineMode mode) override;
    TimelineStyle style() const override { return m_config.style; }
    void setStyle(const TimelineStyle &style) override;
    double zoom() const override { return m_config.zoom; }
    void setZoom(double zoom) override;
    double basePixelsPerMinute() const override { return m_config.basePixelsPerMinute; }
    void setBasePixelsPerMinute(double pixelsPerMinute) override;
    bool followCurrent() const override { return m_config.followCurrent; }
    void setFollowCurrent(bool follow) override;
    qint64 durationMs() const override { return m_config.durationMs; }
    void setDurationMs(qint64 ms) override;
    qint64 windowStartMs() const override { return m_config.windowStartMs; }
    void setWindowStartMs(qint64 ms) override;
    qint64 currentMs() const override { return m_currentMs; }
    void setCurrentMs(qint64 ms) override;

    TimelineSnapshot snapshot() const override;

protected:
    void normalizeWindow();
    void snapWindowToCurrent();

    TimelineConfig m_config;
    qint64 m_currentMs = 0;
};

/** 时间轴控制器：把全局时钟时间映射为时间轴当前时间与进度。 */
class TimelineController : public TimelineModel {
    Q_OBJECT
public:
    explicit TimelineController(IClockSource *clock = nullptr, QObject *parent = nullptr);

    void bindClock(IClockSource *clock);
    void bindClock(ClockController *controller);
    /**
     * 只同步时钟的时长与状态：演出时间的推进由项目定时器统一分发，
     * 避免时钟节拍与项目节拍重复驱动时间轴。
     */
    void bindClockMeta(ClockController *controller);
    IClockSource *clock() const { return m_clock; }
    ClockController *clockController() const { return m_clockController; }

    /** 演出状态：项目的开始/停止信号同步到这里。 */
    bool showRunning() const { return m_showRunning; }

public slots:
    void onClockTick(qint64 nowMs, qint64 prevMs);
    /** 项目开始表演：时间轴进入演出状态。 */
    void onShowStarted();
    /** 项目停止表演：时间轴停在当前时刻。 */
    void onShowStopped();

signals:
    /** 演出状态变化（由项目的开始/停止信号驱动）。 */
    void showStateChanged(bool running);

private slots:
    void onClockDurationChanged(qint64 ms);
    void onClockStateChanged(ls::ClockState state);

private:
    void unbindClock();

    IClockSource *m_clock = nullptr;
    ClockController *m_clockController = nullptr;
    bool m_showRunning = false;
};

} // namespace ls

Q_DECLARE_METATYPE(ls::TimelineConfig)
Q_DECLARE_METATYPE(ls::TimelineSnapshot)
Q_DECLARE_METATYPE(ls::TimelineTick)

#endif // LS_TIMELINE_H
