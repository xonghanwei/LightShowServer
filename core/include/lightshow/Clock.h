#ifndef LS_CLOCK_H
#define LS_CLOCK_H

#include "Interfaces.h"

#include <QElapsedTimer>
#include <QTimer>

namespace ls {

/** 内置时钟：单调计时，ms 精度，支持 seek 与循环归零。 */
class InternalClockSource : public IClockSource {
    Q_OBJECT
public:
    explicit InternalClockSource(QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("internal"); }
    qint64 currentMs() const override { return m_currentMs; }
    qint64 durationMs() const override { return m_durationMs; }
    void setDurationMs(qint64 ms) override;
    ClockState state() const override { return m_state; }

    void start() override;
    void stop() override;
    void pause() override;
    void seek(qint64 ms) override;

    /** 测试/外部驱动用：直接投递一次 tick。 */
    void emitTickForTest(qint64 nowMs, qint64 prevMs);

private slots:
    void onTimeout();

private:
    void setState(ClockState state);
    qint64 clamp(qint64 ms) const;

    QTimer m_timer;
    QElapsedTimer m_elapsed;
    qint64 m_offsetMs = 0;
    qint64 m_currentMs = 0;
    qint64 m_durationMs = 86400000; // 24h
    ClockState m_state = ClockState::Stopped;
};

/** 外部同步时钟：由外部时间戳驱动，不自行计时。 */
class ExternalClockSource : public IClockSource {
    Q_OBJECT
public:
    explicit ExternalClockSource(QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("external"); }
    qint64 currentMs() const override { return m_currentMs; }
    qint64 durationMs() const override { return m_durationMs; }
    void setDurationMs(qint64 ms) override;
    ClockState state() const override { return m_state; }

    void start() override;
    void stop() override;
    void pause() override;
    void seek(qint64 ms) override;

    /** 外部协议收到 syncTime 后调用。 */
    void applyTimestamp(qint64 ms);

private:
    void setState(ClockState state);

    qint64 m_currentMs = 0;
    qint64 m_durationMs = 86400000;
    ClockState m_state = ClockState::Stopped;
};

/** 时钟门面：选择当前时钟源并向所有队列广播 tick / 状态。 */
class ClockController : public QObject {
    Q_OBJECT
public:
    explicit ClockController(QObject *parent = nullptr);

    void setSource(IClockSource *source);
    IClockSource *source() const { return m_source; }

    qint64 currentMs() const;
    qint64 durationMs() const;
    ClockState state() const;
    void setDurationMs(qint64 ms);

    /** 切换到外部时钟并应用一次同步时间戳。 */
    void applyExternalTime(qint64 ms);

public slots:
    void start();
    void stop();
    void pause();
    void seek(qint64 ms);

signals:
    void tick(qint64 nowMs, qint64 prevMs);
    void stateChanged(ls::ClockState state);
    void durationChanged(qint64 ms);

private slots:
    void forwardTick(qint64 nowMs, qint64 prevMs);
    void forwardState(ls::ClockState state);
    void forwardDuration(qint64 ms);

private:
    IClockSource *m_source = nullptr;
    InternalClockSource m_internal;
    ExternalClockSource m_external;
};

} // namespace ls

#endif // LS_CLOCK_H
