#include "lightshow/Clock.h"

namespace ls {

InternalClockSource::InternalClockSource(QObject *parent)
    : IClockSource(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(10);
    connect(&m_timer, &QTimer::timeout, this, &InternalClockSource::onTimeout);
}

void InternalClockSource::setState(ClockState state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged(state);
}

qint64 InternalClockSource::clamp(qint64 ms) const
{
    if (ms < 0)
        return 0;
    if (m_durationMs > 0 && ms > m_durationMs)
        return m_durationMs;
    return ms;
}

void InternalClockSource::setDurationMs(qint64 ms)
{
    m_durationMs = ms > 0 ? ms : 86400000;
    if (m_currentMs > m_durationMs) {
        m_currentMs = m_durationMs;
        m_offsetMs = m_currentMs;
        m_elapsed.restart();
    }
    emit durationChanged(m_durationMs);
}

void InternalClockSource::start()
{
    if (m_state == ClockState::Running)
        return;
    // 开始只是状态触发：从当前时刻继续走，不回到开头。
    m_offsetMs = m_currentMs;
    m_elapsed.restart();
    m_timer.start();
    setState(ClockState::Running);
}

void InternalClockSource::stop()
{
    m_timer.stop();
    // 停止只是状态触发：保留当前时刻，可再次开始继续。
    m_offsetMs = m_currentMs;
    setState(ClockState::Stopped);
}

void InternalClockSource::pause()
{
    if (m_state != ClockState::Running)
        return;
    m_currentMs = clamp(m_offsetMs + m_elapsed.elapsed());
    m_timer.stop();
    setState(ClockState::Paused);
}

void InternalClockSource::seek(qint64 ms)
{
    m_currentMs = clamp(ms);
    m_offsetMs = m_currentMs;
    m_elapsed.restart();
    emit tick(m_currentMs, m_currentMs);
}

void InternalClockSource::emitTickForTest(qint64 nowMs, qint64 prevMs)
{
    m_currentMs = clamp(nowMs);
    emit tick(m_currentMs, prevMs);
}

void InternalClockSource::onTimeout()
{
    const qint64 prev = m_currentMs;
    qint64 now = m_offsetMs + m_elapsed.elapsed();
    if (now >= m_durationMs) {
        emit tick(m_durationMs, prev);
        m_offsetMs = 0;
        m_currentMs = 0;
        m_elapsed.restart();
        return;
    }
    m_currentMs = now;
    emit tick(now, prev);
}

ExternalClockSource::ExternalClockSource(QObject *parent)
    : IClockSource(parent)
{
}

void ExternalClockSource::setState(ClockState state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged(state);
}

void ExternalClockSource::setDurationMs(qint64 ms)
{
    m_durationMs = ms > 0 ? ms : 86400000;
    emit durationChanged(m_durationMs);
}

void ExternalClockSource::start() { setState(ClockState::Running); }

void ExternalClockSource::stop()
{
    // 停止只是状态触发：保留当前时刻。
    setState(ClockState::Stopped);
}

void ExternalClockSource::pause() { setState(ClockState::Paused); }

void ExternalClockSource::seek(qint64 ms)
{
    m_currentMs = qMax<qint64>(0, qMin(ms, m_durationMs));
    emit tick(m_currentMs, m_currentMs);
}

void ExternalClockSource::applyTimestamp(qint64 ms)
{
    if (m_state != ClockState::Running)
        return;
    const qint64 prev = m_currentMs;
    m_currentMs = qMax<qint64>(0, qMin(ms, m_durationMs));
    emit tick(m_currentMs, prev);
}

ClockController::ClockController(QObject *parent)
    : QObject(parent)
{
    setSource(&m_internal);
}

void ClockController::setSource(IClockSource *source)
{
    if (!source)
        return;
    if (m_source) {
        disconnect(m_source, nullptr, this, nullptr);
    }
    m_source = source;
    connect(m_source, &IClockSource::tick, this, &ClockController::forwardTick);
    connect(m_source, &IClockSource::stateChanged, this, &ClockController::forwardState);
    connect(m_source, &IClockSource::durationChanged, this, &ClockController::forwardDuration);
    m_source->setDurationMs(durationMs());
    emit stateChanged(m_source->state());
}

qint64 ClockController::currentMs() const { return m_source ? m_source->currentMs() : 0; }
qint64 ClockController::durationMs() const { return m_source ? m_source->durationMs() : 86400000; }
ClockState ClockController::state() const { return m_source ? m_source->state() : ClockState::Stopped; }

void ClockController::setDurationMs(qint64 ms)
{
    if (m_source)
        m_source->setDurationMs(ms);
}

void ClockController::applyExternalTime(qint64 ms)
{
    setSource(&m_external);
    if (m_external.state() == ClockState::Stopped)
        m_external.start();
    m_external.applyTimestamp(ms);
}

void ClockController::start() { if (m_source) m_source->start(); }
void ClockController::stop() { if (m_source) m_source->stop(); }
void ClockController::pause() { if (m_source) m_source->pause(); }
void ClockController::seek(qint64 ms) { if (m_source) m_source->seek(ms); }

void ClockController::forwardTick(qint64 nowMs, qint64 prevMs) { emit tick(nowMs, prevMs); }
void ClockController::forwardState(ClockState state) { emit stateChanged(state); }
void ClockController::forwardDuration(qint64 ms) { emit durationChanged(ms); }

} // namespace ls
