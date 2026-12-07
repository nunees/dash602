#include "battery_monitor.hpp"

#include <algorithm>
#include <cmath>

namespace {
bool plausible(float v) { return std::isfinite(v) && v >= 5.0f && v <= 20.0f; }

// First-order filter with time constant tau; seeds on the first value.
float ema(float current, float sample, float dt_s, float tau_s)
{
    if (!std::isfinite(current)) return sample;
    const float k = std::clamp(dt_s / tau_s, 0.0f, 1.0f);
    return current + (sample - current) * k;
}
} // namespace

BatteryMonitor::Verdict BatteryMonitor::resting_verdict(float v)
{
    if (!std::isfinite(v)) return Verdict::NONE;
    return v >= RESTING_GOOD_V ? Verdict::GOOD : v >= RESTING_WEAK_V ? Verdict::WEAK : Verdict::BAD;
}

BatteryMonitor::Verdict BatteryMonitor::crank_verdict(float v)
{
    if (!std::isfinite(v)) return Verdict::NONE;
    return v >= CRANK_GOOD_V ? Verdict::GOOD : v >= CRANK_WEAK_V ? Verdict::WEAK : Verdict::BAD;
}

BatteryMonitor::Verdict BatteryMonitor::charging_verdict(float v)
{
    if (!std::isfinite(v)) return Verdict::NONE;
    if (v > CHARGE_HIGH_V) return Verdict::HIGH;
    return v >= CHARGE_GOOD_V ? Verdict::GOOD : v >= CHARGE_WEAK_V ? Verdict::WEAK : Verdict::BAD;
}

void BatteryMonitor::push(const Start &start)
{
    for (std::size_t i = HISTORY - 1; i > 0; --i)
        history_[i] = history_[i - 1];
    history_[0] = start;
    history_count_ = std::min(history_count_ + 1, HISTORY);
}

void BatteryMonitor::set_history(const History &history, std::size_t count)
{
    history_ = history;
    history_count_ = std::min(count, HISTORY);
}

// Engine stopped or link lost: keep this run's charging voltage.
bool BatteryMonitor::finish_run()
{
    const bool changed = run_recorded_ && history_count_ > 0 && std::isfinite(charge_ema_v_) &&
                         running_since_us_ > 0 && last_us_ - running_since_us_ >= static_cast<int64_t>(CHARGE_SETTLE_S * 1e6f);
    if (changed)
        history_[0].charging_v = charge_ema_v_;
    run_recorded_ = false;
    charge_ema_v_ = std::numeric_limits<float>::quiet_NaN();
    charge_judged_ = false;
    running_since_us_ = 0;
    return changed;
}

bool BatteryMonitor::update(int64_t now_us, uint16_t rpm, float volts)
{
    if (!plausible(volts))
        return false;
    const float dt = last_us_ > 0 ? static_cast<float>(now_us - last_us_) / 1e6f : 0.0f;
    last_us_ = now_us;
    live_v_ = volts;
    bool changed = false;

    const Phase next = rpm == 0 ? Phase::OFF : rpm < RUNNING_RPM ? Phase::CRANKING : Phase::RUNNING;

    // ---- Leaving RUNNING: the run is over -------------------------------------
    if (phase_ == Phase::RUNNING && next != Phase::RUNNING)
        changed |= finish_run();

    switch (next)
    {
        case Phase::OFF:
            if (phase_ != Phase::OFF)
            {
                // Fresh key-on period: an older reading must not stand in
                // for this one if the engine is cranked within RESTING_SETTLE_S.
                off_since_us_ = now_us;
                resting_ema_v_ = std::numeric_limits<float>::quiet_NaN();
                resting_v_ = std::numeric_limits<float>::quiet_NaN();
            }
            resting_ema_v_ = ema(resting_ema_v_, volts, dt, 1.0f);
            if (now_us - off_since_us_ >= static_cast<int64_t>(RESTING_SETTLE_S * 1e6f))
                resting_v_ = resting_ema_v_;
            // A failed crank keeps the attempt open for the next try, briefly.
            if (attempt_ && now_us - off_since_us_ >= static_cast<int64_t>(ATTEMPT_TIMEOUT_S * 1e6f))
                attempt_ = false;
            break;

        case Phase::CRANKING:
            if (!attempt_)
            {
                attempt_ = true;
                saw_crank_ = false;
                attempt_min_v_ = std::numeric_limits<float>::quiet_NaN();
                // Only a settled key-on reading counts as "resting".
                attempt_resting_v_ = phase_ == Phase::OFF ? resting_v_ : std::numeric_limits<float>::quiet_NaN();
            }
            saw_crank_ = true;
            attempt_min_v_ = std::isfinite(attempt_min_v_) ? std::min(attempt_min_v_, volts) : volts;
            break;

        case Phase::RUNNING:
            if (phase_ != Phase::RUNNING)
            {
                running_since_us_ = now_us;
                charge_ema_v_ = std::numeric_limits<float>::quiet_NaN();
                charge_judged_ = false;
                // Started straight from OFF between two frames: no crank sample.
                if (!attempt_ && phase_ == Phase::OFF)
                {
                    attempt_ = true;
                    saw_crank_ = false;
                    attempt_min_v_ = std::numeric_limits<float>::quiet_NaN();
                    attempt_resting_v_ = resting_v_;
                }
            }
            {
                const float running_s = static_cast<float>(now_us - running_since_us_) / 1e6f;
                if (attempt_ && running_s >= START_CONFIRM_S)
                {
                    Start start;
                    start.resting_v = attempt_resting_v_;
                    start.crank_min_v = saw_crank_ ? attempt_min_v_ : std::numeric_limits<float>::quiet_NaN();
                    push(start);
                    run_recorded_ = true;
                    attempt_ = false;
                    changed = true;
                    const Verdict crank = crank_verdict(start.crank_min_v);
                    if (crank == Verdict::WEAK || crank == Verdict::BAD ||
                        resting_verdict(start.resting_v) == Verdict::BAD)
                        pending_ |= WARN_BATTERY;
                }
                if (running_s >= CHARGE_SETTLE_S)
                    charge_ema_v_ = ema(charge_ema_v_, volts, dt, 10.0f);
                if (!charge_judged_ && running_s >= CHARGE_WARN_S && std::isfinite(charge_ema_v_))
                {
                    charge_judged_ = true;
                    const Verdict v = charging_verdict(charge_ema_v_);
                    if (v == Verdict::BAD || v == Verdict::HIGH)
                        pending_ |= WARN_CHARGING;
                }
            }
            break;

        case Phase::UNKNOWN:
        default:
            break;
    }
    phase_ = next;
    return changed;
}

bool BatteryMonitor::link_lost()
{
    const bool changed = phase_ == Phase::RUNNING && finish_run();
    phase_ = Phase::UNKNOWN;
    attempt_ = false;
    last_us_ = 0;
    live_v_ = std::numeric_limits<float>::quiet_NaN();
    resting_ema_v_ = std::numeric_limits<float>::quiet_NaN();
    return changed;
}

BatteryMonitor::Snapshot BatteryMonitor::snapshot() const
{
    Snapshot s;
    s.phase = phase_;
    s.live_v = live_v_;
    // Engine off: the live settled reading. Otherwise the one before this start.
    s.resting_v = phase_ == Phase::OFF && std::isfinite(resting_v_) ? resting_v_
                : history_count_ > 0 ? history_[0].resting_v : resting_v_;
    s.resting = resting_verdict(s.resting_v);
    if (history_count_ > 0)
        s.crank = crank_verdict(history_[0].crank_min_v);
    // Running: this run's value once settled. Otherwise: the last run's.
    if (phase_ == Phase::RUNNING)
        s.charging_v = running_since_us_ > 0 &&
                       last_us_ - running_since_us_ >= static_cast<int64_t>(CHARGE_SETTLE_S * 1e6f)
                           ? charge_ema_v_ : std::numeric_limits<float>::quiet_NaN();
    else if (history_count_ > 0)
        s.charging_v = history_[0].charging_v;
    s.charging = charging_verdict(s.charging_v);
    s.history = history_;
    s.history_count = static_cast<uint8_t>(history_count_);
    s.pending = pending_;
    return s;
}
