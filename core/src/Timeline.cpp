#include "lightshow/Timeline.h"

#include <QJsonValue>
#include <QTime>

#include <algorithm>

namespace ls {
namespace {

/**
 * 刻度总量上限：界面需要为每个刻度生成绘制元素，
 * 刻度过密时（例如 24 小时视图下的秒级刻度）缩放会明显卡顿。
 */
constexpr int maxTimelineTicks = kMaxTimelineTicks;

/** 单级刻度上限：避免某一级独占全部额度。 */
constexpr int maxTicksPerLevel = kMaxTicksPerLevel;

qint64 effectiveSpan(const TimelineConfig &config)
{
    const qint64 modeSpan = timelineModeSpanMs(config.mode);
    return qMax<qint64>(1, qMin(modeSpan, config.durationMs));
}

qint64 maxWindowStart(const TimelineConfig &config)
{
    return qMax<qint64>(0, config.durationMs - effectiveSpan(config));
}

QString tickLabel(qint64 timeMs, TimelineTickLevel level)
{
    // 一天结束的时刻（24:00）落在 QTime 之外，钳位后小时级会错标成 23:00。
    // 这里显式给出当天的最后一刻，刻度尺右端显示的就是 23:59。
    if (timeMs >= 86400000) {
        switch (level) {
        case TimelineTickLevel::Hour:
        case TimelineTickLevel::Minute:
            return QStringLiteral("23:59");
        case TimelineTickLevel::Second:
            return QStringLiteral("23:59:59");
        }
    }
    const QTime time = QTime::fromMSecsSinceStartOfDay(static_cast<int>(qMin(timeMs, 86399999)));
    switch (level) {
    case TimelineTickLevel::Hour:   return time.toString(QStringLiteral("HH:00"));
    case TimelineTickLevel::Minute: return time.toString(QStringLiteral("HH:mm"));
    case TimelineTickLevel::Second: return time.toString(QStringLiteral("HH:mm:ss"));
    }
    return QString();
}

/** 各级刻度的候选步长（毫秒，由细到粗）：按像素间距挑选最合适的一个。 */
const QVector<qint64> &secondTickSteps()
{
    static const QVector<qint64> steps = { 1000, 2000, 5000, 10000, 15000, 20000, 30000 };
    return steps;
}

/**
 * 标签粒度候选（毫秒，由细到粗）：
 * 放大时选更细的粒度，标签才能定位到更精确的时刻；
 * 分钟级最细到 5 分钟，再细标签就过密、反而看不清。
 */
const QVector<qint64> &labelSteps()
{
    static const QVector<qint64> steps = {
        1000, 2000, 5000, 10000, 15000, 30000,   // 秒级：仅在像素密度极高时启用
        300000, 600000, 900000, 1800000,          // 分钟级：最细 5 分钟
        3600000, 7200000, 10800000, 21600000, 43200000
    };
    return steps;
}

/** 标签像素间距下限：分钟/小时级标签（HH:mm）之间的最小空隙。 */
constexpr double minLabelSpacingPx = 40.0;

/** 秒级标签（HH:mm:ss）文字更宽，需要更大的间距。 */
constexpr double minSecondLabelSpacingPx = 60.0;

/** 标签像素间距上限：再稀疏屏幕上就没几个标签，失去定位作用。 */
constexpr double maxLabelSpacingPx = 400.0;

/** 标签总数上限：界面要为每个标签创建文本元素，数量必须受控。 */
constexpr int maxTimelineLabels = kMaxTimelineLabels;

const QVector<qint64> &coarseSecondTickSteps()
{
    static const QVector<qint64> steps = { 5000, 10000, 15000, 30000 };
    return steps;
}

const QVector<qint64> &minuteTickSteps()
{
    static const QVector<qint64> steps = { 60000, 120000, 300000, 600000, 900000,
                                           1800000, 3600000, 7200000 };
    return steps;
}

const QVector<qint64> &fiveMinuteTickSteps()
{
    static const QVector<qint64> steps = { 300000, 600000, 900000, 1800000, 3600000,
                                           7200000, 10800000, 21600000, 43200000 };
    return steps;
}

const QVector<qint64> &hourTickSteps()
{
    static const QVector<qint64> steps = { 3600000, 7200000, 10800000, 21600000, 43200000 };
    return steps;
}

/**
 * 按像素间距与刻度额度挑选步长：
 * - 相邻刻度的像素间距必须不小于该级最小间距（否则刻度糊成一片，看不出层次）；
 * - 刻度数量必须落在额度内（否则改用更粗的步长）；
 * - 步长必须严格大于同族上一级（minStepExclusive），否则同族两级会落在同一批时刻上，
 *   去重时细的一层会被整层吃掉。
 * 都不满足时返回 0，表示该级不绘制。
 */
qint64 pickTickStep(double pixelsPerMinute, double minSpacingPx, qint64 spanMs,
                    int budget, const QVector<qint64> &candidates, qint64 minStepExclusive = 0)
{
    for (int i = 0; i < candidates.size(); ++i) {
        const qint64 step = candidates.at(i);
        if (step <= minStepExclusive)
            continue;                                   // 必须比同族上一级更粗
        const double spacingPx = step / 60000.0 * pixelsPerMinute;
        if (spacingPx < minSpacingPx)
            continue;                                   // 太密：看不清
        const qint64 count = spanMs / step + 1;
        if (count > maxTicksPerLevel || count > budget)
            continue;                                   // 额度不足：换更粗的步长
        return step;
    }
    return 0;
}

/**
 * 挑选标签粒度（返回 0 表示不显示标签）：
 * - 密度下限：相邻标签的像素间距必须容得下标签文字，否则文字会重叠；
 * - 密度上限：间距也不能太大，否则屏幕上没几个标签，失去定位作用；
 * - 数量上限：标签总数受控，避免界面元素过多；
 * - 对齐要求：标签步长必须是同族刻度步长的整数倍，标签才会落在刻度上；
 * - 小时制视图优先整点对齐（低缩放保持整点标签观感），放大后逐步细分；
 * - 兜底：像素密度极端时若一个候选都不落在可读区间内，
 *   退化为最细的可用粒度，保证任何情况下都有标签可看。
 */
qint64 pickLabelStep(double pixelsPerMinute, qint64 spanMs, bool minuteView,
                     const QVector<qint64> &coarseSteps, const QVector<qint64> &fineSteps)
{
    qint64 fallback = 0;      // 落在可读密度区间内的最细粒度
    qint64 relaxed = 0;       // 放宽间距限制后的最细粒度（保证有标签）
    qint64 hourStep = 0;      // 最细的整点粒度
    for (qint64 step : labelSteps()) {
        const bool second = step < 60000;
        const QVector<qint64> &family = second ? fineSteps : coarseSteps;
        const double spacingPx = step / 60000.0 * pixelsPerMinute;
        const double minSpacing = second ? minSecondLabelSpacingPx : minLabelSpacingPx;
        if (spanMs / step + 1 > maxTimelineLabels)
            continue;                              // 标签太多：换更粗的粒度
        bool aligned = false;
        for (qint64 levelStep : family) {
            if (levelStep > 0 && step % levelStep == 0) {
                aligned = true;
                break;
            }
        }
        if (!aligned)
            continue;                              // 没有对应刻度可以承载标签
        if (relaxed == 0)
            relaxed = step;                       // 兜底粒度：忽略密度区间
        if (spacingPx < minSpacing)
            continue;                              // 太密：文字会重叠
        if (spacingPx > maxLabelSpacingPx)
            break;                                 // 更粗的只会更稀疏
        if (fallback == 0)
            fallback = step;
        if (!second && step % 3600000 == 0) {
            hourStep = step;                       // 由细到粗，第一个即最细整点
            break;
        }
    }
    if (!minuteView && hourStep > 0)
        return hourStep;
    if (fallback > 0)
        return fallback;
    return relaxed;
}

QVector<TimelineTick> buildTicks(const TimelineConfig &config, qint64 windowStartMs, qint64 spanMs)
{
    const double pixelsPerMinute = qMax(0.01, config.basePixelsPerMinute * config.zoom);
    const TimelineStyle &style = config.style;
    // 小时视图（24/12/6/3h）只标小时；分钟视图（1h）只标分钟。
    const bool minuteView = spanMs <= 2 * 3600000;

    QVector<TimelineTick> ticks;
    ticks.reserve(maxTimelineTicks);
    // 额度由粗到细分配：先保证小时、分钟级刻度，秒级细刻度使用剩余额度。
    int budget = maxTimelineTicks;

    const auto addLevel = [&](TimelineTickLevel level, const TimelineTickLevelStyle &levelStyle,
                               const QVector<qint64> &candidates, int weight, int lengthPx,
                               int widthPx, qint64 minStepExclusive) -> qint64 {
        if (!levelStyle.visible)
            return 0;
        const qint64 step = pickTickStep(pixelsPerMinute, levelStyle.minSpacingPx, spanMs,
                                         budget, candidates, minStepExclusive);
        if (step <= 0)
            return 0;
        const qint64 count = spanMs / step + 1;
        const qint64 windowEndMs = windowStartMs + spanMs;
        const qint64 first = ((windowStartMs + step - 1) / step) * step;
        for (qint64 timeMs = first; timeMs <= windowEndMs; timeMs += step) {
            TimelineTick tick;
            tick.level = level;
            tick.timeMs = timeMs;
            tick.positionPx = (timeMs - windowStartMs) / 60000.0 * pixelsPerMinute;
            tick.weight = weight;
            tick.lengthPx = lengthPx;
            tick.widthPx = widthPx;
            ticks.append(tick);
        }
        budget -= static_cast<int>(count);
        return step;
    };

    // 小时级：最粗的一层，先占额度。
    const qint64 hourStep = addLevel(TimelineTickLevel::Hour, style.hour, hourTickSteps(),
                                     4, style.hour.lengthPx + 4, style.hour.widthPx, 0);
    // 分钟级与 5 分钟级：5 分钟级必须比分钟级更粗，否则两层落在同一批时刻上。
    const qint64 minuteStep = addLevel(TimelineTickLevel::Minute, style.minute, minuteTickSteps(),
                                       2, style.minute.lengthPx, style.minute.widthPx, 0);
    const qint64 fiveMinuteStep = addLevel(TimelineTickLevel::Minute, style.minute, fiveMinuteTickSteps(),
                                            3, style.minute.lengthPx + 6, style.minute.widthPx + 1, minuteStep);
    // 秒级：最细的一层，只在剩余额度允许时绘制。
    const qint64 secondStep = addLevel(TimelineTickLevel::Second, style.second, secondTickSteps(),
                                        0, style.second.lengthPx, style.second.widthPx, 0);
    // 加粗秒级：比秒级更粗的一档，同样受额度约束。
    const qint64 coarseSecondStep = addLevel(TimelineTickLevel::Second, style.second, coarseSecondTickSteps(),
                                              1, style.second.lengthPx + 4, style.second.widthPx, secondStep);

    std::stable_sort(ticks.begin(), ticks.end(),
                     [](const TimelineTick &a, const TimelineTick &b) {
                         if (a.timeMs != b.timeMs)
                             return a.timeMs < b.timeMs;
                         return a.weight > b.weight;
                     });
    QVector<TimelineTick> unique;
    unique.reserve(ticks.size());
    qint64 lastTime = -1;
    for (const TimelineTick &tick : ticks) {
        if (tick.timeMs == lastTime)
            continue;
        unique.append(tick);
        lastTime = tick.timeMs;
    }

    // 标签粒度随缩放自适应：放大后自动细分（分钟视图可到秒级，小时视图优先整点），
    // 保证屏幕上始终有足够密度的标签可以定位时间。
    const QVector<qint64> coarseSteps = { hourStep, minuteStep, fiveMinuteStep };
    const QVector<qint64> fineSteps = { secondStep, coarseSecondStep };
    const qint64 labelStep = pickLabelStep(pixelsPerMinute, spanMs, minuteView,
                                           coarseSteps, fineSteps);
    if (labelStep > 0) {
        // 标签格式随粒度变化：小时级 HH:00，分钟级 HH:mm，秒级 HH:mm:ss。
        const TimelineTickLevel labelLevel = labelStep >= 3600000 ? TimelineTickLevel::Hour
                                      : labelStep >= 60000     ? TimelineTickLevel::Minute
                                                                : TimelineTickLevel::Second;
        // 标签只打在权重不低于该粒度的刻度上：分钟级标签打在分钟/5分钟/小时刻度上，
        // 秒级标签打在秒级刻度上，避免同一时刻出现重复标注。
        const int minWeight = labelStep >= 60000 ? 2 : 0;
        for (TimelineTick &tick : unique) {
            if (tick.weight < minWeight)
                continue;
            if (tick.timeMs % labelStep != 0)
                continue;
            tick.label = tickLabel(tick.timeMs, labelLevel);
        }
    }
    return unique;
}

double progressRatioOf(const TimelineConfig &config, qint64 currentMs)
{
    const qint64 span = effectiveSpan(config);
    const qint64 start = qBound<qint64>(0, config.windowStartMs, maxWindowStart(config));
    const qint64 clipped = qBound(start, currentMs, start + span);
    return span > 0 ? static_cast<double>(clipped - start) / static_cast<double>(span) : 0.0;
}

} // namespace

QString timelineModeToString(TimelineMode mode)
{
    switch (mode) {
    case TimelineMode::Hours24: return QStringLiteral("24h");
    case TimelineMode::Hours12: return QStringLiteral("12h");
    case TimelineMode::Hours6:  return QStringLiteral("6h");
    case TimelineMode::Hours3:  return QStringLiteral("3h");
    case TimelineMode::Hours1:  return QStringLiteral("1h");
    }
    return QStringLiteral("24h");
}

TimelineMode timelineModeFromString(const QString &text, bool *ok)
{
    const QString value = text.trimmed().toLower();
    if (value == QStringLiteral("24h") || value == QStringLiteral("24")
        || value == QStringLiteral("hours24")) {
        if (ok) *ok = true;
        return TimelineMode::Hours24;
    }
    if (value == QStringLiteral("12h") || value == QStringLiteral("12")
        || value == QStringLiteral("hours12")) {
        if (ok) *ok = true;
        return TimelineMode::Hours12;
    }
    if (value == QStringLiteral("6h") || value == QStringLiteral("6")
        || value == QStringLiteral("hours6")) {
        if (ok) *ok = true;
        return TimelineMode::Hours6;
    }
    if (value == QStringLiteral("3h") || value == QStringLiteral("3")
        || value == QStringLiteral("hours3")) {
        if (ok) *ok = true;
        return TimelineMode::Hours3;
    }
    if (value == QStringLiteral("1h") || value == QStringLiteral("1")
        || value == QStringLiteral("hours1")) {
        if (ok) *ok = true;
        return TimelineMode::Hours1;
    }
    if (ok) *ok = false;
    return TimelineMode::Hours24;
}

QString timelineModeDisplayName(TimelineMode mode)
{
    switch (mode) {
    case TimelineMode::Hours24: return QStringLiteral("24 小时制");
    case TimelineMode::Hours12: return QStringLiteral("12 小时制");
    case TimelineMode::Hours6:  return QStringLiteral("6 小时制");
    case TimelineMode::Hours3:  return QStringLiteral("3 小时制");
    case TimelineMode::Hours1:  return QStringLiteral("1 小时制");
    }
    return QStringLiteral("24 小时制");
}

qint64 timelineModeSpanMs(TimelineMode mode)
{
    const qint64 hourMs = 3600000;
    switch (mode) {
    case TimelineMode::Hours24: return hourMs * 24;
    case TimelineMode::Hours12: return hourMs * 12;
    case TimelineMode::Hours6:  return hourMs * 6;
    case TimelineMode::Hours3:  return hourMs * 3;
    case TimelineMode::Hours1:  return hourMs;
    }
    return hourMs * 24;
}

QString timelineTickLevelToString(TimelineTickLevel level)
{
    switch (level) {
    case TimelineTickLevel::Hour:   return QStringLiteral("hour");
    case TimelineTickLevel::Minute: return QStringLiteral("minute");
    case TimelineTickLevel::Second: return QStringLiteral("second");
    }
    return QStringLiteral("minute");
}

TimelineTickLevel timelineTickLevelFromString(const QString &text, bool *ok)
{
    const QString value = text.trimmed().toLower();
    if (value == QStringLiteral("hour")) { if (ok) *ok = true; return TimelineTickLevel::Hour; }
    if (value == QStringLiteral("second")) { if (ok) *ok = true; return TimelineTickLevel::Second; }
    if (value == QStringLiteral("minute") || value.isEmpty()) {
        if (ok) *ok = true;
        return TimelineTickLevel::Minute;
    }
    if (ok) *ok = false;
    return TimelineTickLevel::Minute;
}

QJsonObject TimelineTickLevelStyle::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("color"), colorToString(color));
    obj.insert(QStringLiteral("widthPx"), widthPx);
    obj.insert(QStringLiteral("lengthPx"), lengthPx);
    obj.insert(QStringLiteral("labelFontSize"), labelFontSize);
    obj.insert(QStringLiteral("visible"), visible);
    obj.insert(QStringLiteral("showLabel"), showLabel);
    obj.insert(QStringLiteral("minSpacingPx"), minSpacingPx);
    return obj;
}

TimelineTickLevelStyle TimelineTickLevelStyle::fromJson(const QJsonObject &obj)
{
    TimelineTickLevelStyle style;
    if (obj.isEmpty())
        return style;
    style.color = colorFromString(obj.value(QStringLiteral("color")).toString(), style.color);
    style.widthPx = qBound(1, obj.value(QStringLiteral("widthPx")).toInt(style.widthPx), 16);
    style.lengthPx = qBound(0, obj.value(QStringLiteral("lengthPx")).toInt(style.lengthPx), 128);
    style.labelFontSize = qBound(6, obj.value(QStringLiteral("labelFontSize")).toInt(style.labelFontSize), 48);
    style.visible = obj.value(QStringLiteral("visible")).toBool(style.visible);
    style.showLabel = obj.value(QStringLiteral("showLabel")).toBool(style.showLabel);
    style.minSpacingPx = qBound(0.0, obj.value(QStringLiteral("minSpacingPx")).toDouble(style.minSpacingPx), 1000.0);
    return style;
}

QJsonObject TimelineStyle::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("background"), colorToString(background));
    QJsonObject ticks;
    ticks.insert(QStringLiteral("hour"), hour.toJson());
    ticks.insert(QStringLiteral("minute"), minute.toJson());
    ticks.insert(QStringLiteral("second"), second.toJson());
    obj.insert(QStringLiteral("ticks"), ticks);
    return obj;
}

TimelineStyle TimelineStyle::fromJson(const QJsonObject &obj)
{
    TimelineStyle style;
    if (obj.isEmpty())
        return style;
    style.background = colorFromString(obj.value(QStringLiteral("background")).toString(), style.background);
    const QJsonObject ticks = obj.value(QStringLiteral("ticks")).toObject();
    style.hour = TimelineTickLevelStyle::fromJson(ticks.value(QStringLiteral("hour")).toObject());
    style.minute = TimelineTickLevelStyle::fromJson(ticks.value(QStringLiteral("minute")).toObject());
    style.second = TimelineTickLevelStyle::fromJson(ticks.value(QStringLiteral("second")).toObject());
    return style;
}

QJsonObject TimelineConfig::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("mode"), timelineModeToString(mode));
    obj.insert(QStringLiteral("zoom"), zoom);
    obj.insert(QStringLiteral("basePixelsPerMinute"), basePixelsPerMinute);
    obj.insert(QStringLiteral("followCurrent"), followCurrent);
    obj.insert(QStringLiteral("windowStartMs"), static_cast<qint64>(windowStartMs));
    obj.insert(QStringLiteral("durationMs"), static_cast<qint64>(durationMs));
    obj.insert(QStringLiteral("style"), style.toJson());
    return obj;
}

TimelineConfig TimelineConfig::fromJson(const QJsonObject &obj)
{
    TimelineConfig config;
    if (obj.isEmpty())
        return config;
    bool modeOk = false;
    config.mode = timelineModeFromString(obj.value(QStringLiteral("mode")).toString(), &modeOk);
    if (!modeOk)
        config.mode = TimelineMode::Hours24;
    config.zoom = qBound(kMinTimelineZoom,
                         obj.value(QStringLiteral("zoom")).toDouble(config.zoom),
                         kMaxTimelineZoom);
    config.basePixelsPerMinute = qBound(
        0.05, obj.value(QStringLiteral("basePixelsPerMinute")).toDouble(config.basePixelsPerMinute), 100.0);
    config.followCurrent = obj.value(QStringLiteral("followCurrent")).toBool(config.followCurrent);
    config.windowStartMs = qMax<qint64>(0, obj.value(QStringLiteral("windowStartMs"))
                                             .toVariant().toLongLong());
    config.durationMs = qMax<qint64>(1, obj.value(QStringLiteral("durationMs"))
                                           .toVariant().toLongLong());
    config.style = TimelineStyle::fromJson(obj.value(QStringLiteral("style")).toObject());
    config.windowStartMs = qBound<qint64>(0, config.windowStartMs, maxWindowStart(config));
    return config;
}

TimelineModel::TimelineModel(QObject *parent)
    : ITimeline(parent)
{
}

void TimelineModel::normalizeWindow()
{
    m_config.durationMs = qMax<qint64>(1, m_config.durationMs);
    m_config.windowStartMs = qBound<qint64>(0, m_config.windowStartMs, maxWindowStart(m_config));
}

void TimelineModel::snapWindowToCurrent()
{
    const qint64 span = effectiveSpan(m_config);
    m_config.windowStartMs = qBound<qint64>(0, m_currentMs - span / 2, maxWindowStart(m_config));
}

void TimelineModel::setConfig(const TimelineConfig &config)
{
    m_config = config;
    m_config.zoom = qBound(kMinTimelineZoom, m_config.zoom, kMaxTimelineZoom);
    m_config.basePixelsPerMinute = qBound(0.05, m_config.basePixelsPerMinute, 100.0);
    m_currentMs = qBound<qint64>(0, m_currentMs, m_config.durationMs);
    normalizeWindow();
    if (m_config.followCurrent
        && (m_currentMs < m_config.windowStartMs || m_currentMs >= m_config.windowStartMs + effectiveSpan(m_config)))
        snapWindowToCurrent();

    emit configChanged();
    emit modeChanged(m_config.mode);
    emit styleChanged();
    emit zoomChanged(m_config.zoom);
    emit windowChanged(m_config.windowStartMs);
    emit progressChanged(progressRatioOf(m_config, m_currentMs));
}

void TimelineModel::setMode(TimelineMode mode)
{
    if (m_config.mode == mode)
        return;
    m_config.mode = mode;
    normalizeWindow();
    if (m_config.followCurrent)
        snapWindowToCurrent();
    emit modeChanged(mode);
    emit configChanged();
    emit windowChanged(m_config.windowStartMs);
    emit progressChanged(progressRatioOf(m_config, m_currentMs));
}

void TimelineModel::setStyle(const TimelineStyle &style)
{
    m_config.style = style;
    emit styleChanged();
    emit configChanged();
}

void TimelineModel::setZoom(double zoom)
{
    const double value = qBound(kMinTimelineZoom, zoom, kMaxTimelineZoom);
    if (qFuzzyCompare(m_config.zoom, value))
        return;
    m_config.zoom = value;
    emit zoomChanged(value);
    emit configChanged();
}

void TimelineModel::setBasePixelsPerMinute(double pixelsPerMinute)
{
    const double value = qBound(0.05, pixelsPerMinute, 100.0);
    if (qFuzzyCompare(m_config.basePixelsPerMinute, value))
        return;
    m_config.basePixelsPerMinute = value;
    emit configChanged();
}

void TimelineModel::setFollowCurrent(bool follow)
{
    if (m_config.followCurrent == follow)
        return;
    m_config.followCurrent = follow;
    emit configChanged();
    if (follow)
        snapWindowToCurrent();
}

void TimelineModel::setDurationMs(qint64 ms)
{
    const qint64 duration = qMax<qint64>(1, ms);
    if (m_config.durationMs == duration)
        return;
    m_config.durationMs = duration;
    m_currentMs = qBound<qint64>(0, m_currentMs, duration);
    normalizeWindow();
    emit configChanged();
    emit windowChanged(m_config.windowStartMs);
    emit currentTimeChanged(m_currentMs);
}

void TimelineModel::setWindowStartMs(qint64 ms)
{
    const qint64 before = m_config.windowStartMs;
    m_config.windowStartMs = ms;
    normalizeWindow();
    if (m_config.windowStartMs == before)
        return;
    emit windowChanged(m_config.windowStartMs);
    emit configChanged();
    emit progressChanged(progressRatioOf(m_config, m_currentMs));
}

void TimelineModel::setCurrentMs(qint64 ms)
{
    const qint64 value = qBound<qint64>(0, ms, m_config.durationMs);
    const qint64 previousWindow = m_config.windowStartMs;
    const bool outside = value < m_config.windowStartMs
                      || value >= m_config.windowStartMs + effectiveSpan(m_config);
    m_currentMs = value;
    if (m_config.followCurrent && outside)
        snapWindowToCurrent();

    emit currentTimeChanged(m_currentMs);
    if (m_config.windowStartMs != previousWindow) {
        emit windowChanged(m_config.windowStartMs);
        emit configChanged();
    }
    emit progressChanged(progressRatioOf(m_config, m_currentMs));
}

TimelineSnapshot TimelineModel::snapshot() const
{
    TimelineSnapshot result;
    result.config = m_config;
    result.config.windowStartMs = qBound<qint64>(0, m_config.windowStartMs, maxWindowStart(m_config));
    result.currentMs = m_currentMs;
    result.pixelsPerMinute = qMax(0.01, m_config.basePixelsPerMinute * m_config.zoom);

    const qint64 span = effectiveSpan(m_config);
    const qint64 start = result.config.windowStartMs;
    result.progressMs = qBound(start, m_currentMs, start + span);
    result.progressRatio = span > 0
                         ? static_cast<double>(result.progressMs - start) / static_cast<double>(span)
                         : 0.0;
    result.contentWidthPx = span / 60000.0 * result.pixelsPerMinute;
    result.ticks = buildTicks(result.config, start, span);
    return result;
}

TimelineController::TimelineController(IClockSource *clock, QObject *parent)
    : TimelineModel(parent)
{
    bindClock(clock);
}

void TimelineController::unbindClock()
{
    if (m_clock)
        disconnect(m_clock, nullptr, this, nullptr);
    if (m_clockController)
        disconnect(m_clockController, nullptr, this, nullptr);
    m_clock = nullptr;
    m_clockController = nullptr;
}

void TimelineController::bindClock(IClockSource *clock)
{
    unbindClock();
    m_clock = clock;
    if (!m_clock)
        return;
    connect(m_clock, &IClockSource::tick, this, &TimelineController::onClockTick);
    connect(m_clock, &IClockSource::durationChanged, this, &TimelineController::onClockDurationChanged);
    connect(m_clock, &IClockSource::stateChanged, this, &TimelineController::onClockStateChanged);
    setDurationMs(m_clock->durationMs());
    setCurrentMs(m_clock->currentMs());
}

void TimelineController::bindClock(ClockController *controller)
{
    unbindClock();
    m_clockController = controller;
    if (!m_clockController)
        return;
    connect(m_clockController, &ClockController::tick, this, &TimelineController::onClockTick);
    connect(m_clockController, &ClockController::durationChanged,
            this, &TimelineController::onClockDurationChanged);
    connect(m_clockController, &ClockController::stateChanged,
            this, &TimelineController::onClockStateChanged);
    setDurationMs(m_clockController->durationMs());
    setCurrentMs(m_clockController->currentMs());
}

void TimelineController::bindClockMeta(ClockController *controller)
{
    // 演出时间的推进由项目定时器统一分发，这里只同步时长与状态，
    // 避免时钟节拍与项目节拍重复驱动时间轴。
    unbindClock();
    m_clockController = controller;
    if (!m_clockController)
        return;
    connect(m_clockController, &ClockController::durationChanged,
            this, &TimelineController::onClockDurationChanged);
    connect(m_clockController, &ClockController::stateChanged,
            this, &TimelineController::onClockStateChanged);
    setDurationMs(m_clockController->durationMs());
    setCurrentMs(m_clockController->currentMs());
}

void TimelineController::onClockTick(qint64 nowMs, qint64 prevMs)
{
    Q_UNUSED(prevMs)
    setCurrentMs(nowMs);
}

void TimelineController::onShowStarted()
{
    // 开始只是状态触发：时间轴保留当前时刻，不回到开头。
    if (m_showRunning)
        return;
    m_showRunning = true;
    emit showStateChanged(true);
}

void TimelineController::onShowStopped()
{
    // 停止只是状态触发：时间轴停在当前时刻。
    if (!m_showRunning)
        return;
    m_showRunning = false;
    emit showStateChanged(false);
}

void TimelineController::onClockDurationChanged(qint64 ms)
{
    setDurationMs(ms);
}

void TimelineController::onClockStateChanged(ClockState state)
{
    // 停止/暂停只是状态触发：时间轴保留当前时刻，不回到开头。
    Q_UNUSED(state)
}

} // namespace ls
