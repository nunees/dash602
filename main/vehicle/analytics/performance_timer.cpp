#include "performance_timer.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float MOVING_KMH = 0.5f;      // standing start detected above this
constexpr double ARM_STOPPED_S = 0.5;   // must be stopped this long to arm
constexpr double MAX_FRAME_GAP_S = 1.5; // larger gaps invalidate interpolation
constexpr double ZERO_100_MAX_S = 40.0;
constexpr double QUARTER_MAX_S = 60.0;
constexpr double MID_MAX_S = 30.0;
constexpr double BRAKE_MAX_S = 20.0;
constexpr float LIFT_ABORT_KMH = 8.0f;  // acceleration run aborts if speed falls this much
constexpr float QUARTER_M = 400.0f;

// Time at which speed crossed `level` between (t0,v0) and (t1,v1).
double cross(double t0, float v0, double t1, float v1, float level)
{
    if (v1 == v0) return t1;
    const double k = std::clamp(static_cast<double>(level - v0) / static_cast<double>(v1 - v0), 0.0, 1.0);
    return t0 + (t1 - t0) * k;
}
bool better(float candidate, float current) { return std::isfinite(candidate) && (!std::isfinite(current) || candidate < current); }
} // namespace

const char *PerformanceTimer::name(Test test)
{
    switch (test)
    {
        case Test::ZERO_100:    return "0-100";
        case Test::QUARTER:     return "400 m";
        case Test::MID_60_100:  return "60-100";
        case Test::BRAKE_100_0: return "100-0";
        default:                return "--";
    }
}

void PerformanceTimer::interrupt()
{
    for (auto &r : runs_) r.active = false;
    has_prev_ = false;
    launch_armed_ = false;
    brake_armed_ = false;
    stopped_since_s_ = -1.0;
}

void PerformanceTimer::reset_best()
{
    for (auto &b : best_) b = Result { };
}

void PerformanceTimer::finish(Test test, double end_s, float extra)
{
    Run &r = run(test);
    r.active = false;
    const std::size_t i = static_cast<std::size_t>(test);
    Result result { static_cast<float>(end_s - r.start_s), extra };
    if (!(result.seconds > 0.0f)) return;
    last_[i] = result;
    if (better(result.seconds, best_[i].seconds)) best_[i] = result;
    ++result_count_;
    new_result_ = true;
    new_test_ = test;
}

bool PerformanceTimer::take_new_result(Test &test, Result &result)
{
    if (!new_result_) return false;
    new_result_ = false;
    test = new_test_;
    result = last_[static_cast<std::size_t>(test)];
    return true;
}

void PerformanceTimer::update(float v, int64_t time_us)
{
    const double t = static_cast<double>(time_us) / 1e6;
    if (!std::isfinite(v) || v < 0.0f)
    {
        interrupt();
        return;
    }
    now_s_ = t;
    speed_ = v;
    if (!has_prev_ || t - prev_s_ > MAX_FRAME_GAP_S || t <= prev_s_)
    {
        // First frame or a gap: restart cleanly from here.
        for (auto &r : runs_) r.active = false;
        has_prev_ = true;
        prev_s_ = t;
        prev_kmh_ = v;
        stopped_since_s_ = v < MOVING_KMH ? t : -1.0;
        launch_armed_ = false;
        brake_armed_ = v >= 100.0f;
        return;
    }

    const double t0 = prev_s_;
    const float v0 = prev_kmh_;
    const double dt = t - t0;
    const double step_m = (static_cast<double>(v0) + v) / 2.0 / 3.6 * dt; // trapezoid

    // ---- Arming ---------------------------------------------------------
    if (v < MOVING_KMH)
    {
        if (stopped_since_s_ < 0.0) stopped_since_s_ = t;
        if (t - stopped_since_s_ >= ARM_STOPPED_S) launch_armed_ = true;
    }
    else
    {
        stopped_since_s_ = -1.0;
    }
    if (v >= 100.0f) brake_armed_ = true;

    // ---- Standing start: 0-100 and 400 m ------------------------------------
    if (launch_armed_ && v0 < MOVING_KMH && v >= MOVING_KMH)
    {
        const double start = cross(t0, v0, t, v, MOVING_KMH);
        for (Test test : { Test::ZERO_100, Test::QUARTER })
            run(test) = Run { true, start, 0.0, v };
        launch_armed_ = false;
    }

    // ---- Rolling 60-100 --------------------------------------------------------
    if (!run(Test::MID_60_100).active && v0 < 60.0f && v >= 60.0f && v0 >= 30.0f)
        run(Test::MID_60_100) = Run { true, cross(t0, v0, t, v, 60.0f), 0.0, v };

    // ---- Braking 100-0 ---------------------------------------------------------
    if (brake_armed_ && !run(Test::BRAKE_100_0).active && v0 >= 100.0f && v < 100.0f)
    {
        const double start = cross(t0, v0, t, v, 100.0f);
        run(Test::BRAKE_100_0) = Run { true, start, 0.0, v0 };
        brake_armed_ = false;
    }

    // ---- Progress ---------------------------------------------------------------
    for (std::size_t i = 0; i < COUNT; ++i)
    {
        Run &r = runs_[i];
        if (!r.active) continue;
        const Test test = static_cast<Test>(i);
        r.distance_m += step_m;
        r.peak_kmh = std::max(r.peak_kmh, v);
        const double elapsed = t - r.start_s;

        switch (test)
        {
            case Test::ZERO_100:
                if (v >= 100.0f) finish(test, cross(t0, v0, t, v, 100.0f), NONE);
                else if (v < MOVING_KMH || v < r.peak_kmh - LIFT_ABORT_KMH || elapsed > ZERO_100_MAX_S) abort(test);
                break;
            case Test::QUARTER:
                if (r.distance_m >= QUARTER_M)
                {
                    // Interpolate the 400 m mark inside this frame step.
                    const double before = r.distance_m - step_m;
                    const double k = step_m > 0.0 ? (QUARTER_M - before) / step_m : 1.0;
                    const double at = t0 + dt * std::clamp(k, 0.0, 1.0);
                    const float trap = v0 + static_cast<float>(k) * (v - v0);
                    finish(test, at, trap);
                }
                else if (v < MOVING_KMH || v < r.peak_kmh - LIFT_ABORT_KMH || elapsed > QUARTER_MAX_S) abort(test);
                break;
            case Test::MID_60_100:
                if (v >= 100.0f) finish(test, cross(t0, v0, t, v, 100.0f), NONE);
                else if (v < 55.0f || elapsed > MID_MAX_S) abort(test);
                break;
            case Test::BRAKE_100_0:
                if (v < MOVING_KMH)
                {
                    const double at = cross(t0, v0, t, v, MOVING_KMH);
                    finish(test, at, static_cast<float>(r.distance_m));
                }
                else if (v > v0 + 3.0f || elapsed > BRAKE_MAX_S) abort(test); // accelerated again
                break;
            default:
                break;
        }
    }

    prev_s_ = t;
    prev_kmh_ = v;
}

PerformanceTimer::Snapshot PerformanceTimer::snapshot() const
{
    Snapshot s { };
    s.last = last_;
    s.best = best_;
    s.launch_armed = launch_armed_;
    s.speed_kmh = speed_;
    s.result_count = result_count_;
    // Report the run most likely being watched: 0-100 first, then the rest
    // of the 400 m, then rolling / braking.
    for (Test test : { Test::ZERO_100, Test::QUARTER, Test::MID_60_100, Test::BRAKE_100_0 })
    {
        const Run &r = runs_[static_cast<std::size_t>(test)];
        if (r.active)
        {
            s.running = static_cast<int8_t>(test);
            s.running_seconds = static_cast<float>(now_s_ - r.start_s);
            break;
        }
    }
    return s;
}
