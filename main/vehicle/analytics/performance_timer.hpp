#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

// Acceleration / braking timers from the ECU speed signal. Crossing times
// are linearly interpolated between frames, so results resolve better than
// the frame period despite the 1 km/h speed steps. Not thread-safe.
class PerformanceTimer
{
public:
    enum class Test : uint8_t
    {
        ZERO_100,   // standing start to 100 km/h
        QUARTER,    // standing start, 400 m (time + trap speed)
        MID_60_100, // rolling 60 -> 100 km/h (overtaking)
        BRAKE_100_0,// 100 -> 0 km/h (time + distance)
        COUNT
    };
    static constexpr std::size_t COUNT = static_cast<std::size_t>(Test::COUNT);
    static constexpr float NONE = std::numeric_limits<float>::quiet_NaN();

    struct Result
    {
        float seconds = NONE;
        float extra = NONE; // QUARTER: trap speed km/h; BRAKE: distance m
    };

    struct Snapshot
    {
        std::array<Result, COUNT> last { };
        std::array<Result, COUNT> best { };
        bool launch_armed = false;   // stopped: 0-100 / 400 m ready
        int8_t running = -1;         // Test index being timed, -1 = none
        float running_seconds = 0.0f;
        float speed_kmh = 0.0f;
        uint32_t result_count = 0;   // increments on every finished run
    };

    // speed in km/h, time in microseconds (monotonic).
    void update(float speed_kmh, int64_t time_us);
    // Link lost / invalid data: abort runs, keep results.
    void interrupt();
    void reset_best();

    Snapshot snapshot() const;
    // For persistence (NVS).
    const std::array<Result, COUNT> &best() const { return best_; }
    void set_best(const std::array<Result, COUNT> &best) { best_ = best; }
    // True once after each finished run (caller persists / logs it).
    bool take_new_result(Test &test, Result &result);

    static const char *name(Test test);

private:
    struct Run
    {
        bool active = false;
        double start_s = 0.0;
        double distance_m = 0.0;
        float peak_kmh = 0.0f;
    };

    std::array<Result, COUNT> last_ { };
    std::array<Result, COUNT> best_ { };
    std::array<Run, COUNT> runs_ { };

    bool has_prev_ = false;
    double prev_s_ = 0.0;
    float prev_kmh_ = 0.0f;
    double stopped_since_s_ = -1.0;
    bool launch_armed_ = false;
    bool brake_armed_ = false;
    double now_s_ = 0.0;
    float speed_ = 0.0f;
    uint32_t result_count_ = 0;
    bool new_result_ = false;
    Test new_test_ = Test::ZERO_100;

    void finish(Test test, double end_s, float extra);
    void abort(Test test) { runs_[static_cast<std::size_t>(test)].active = false; }
    Run &run(Test test) { return runs_[static_cast<std::size_t>(test)]; }
};
