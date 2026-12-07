#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

// Battery and charging health from the ECU battery voltage and rpm.
// Not thread-safe: VehicleAnalytics calls it under its own mutex.
//
// For every engine start it records:
//   resting  - voltage with the key on and the engine off, just before;
//   crank    - lowest voltage while the starter turned (rpm under RUNNING_RPM);
//   charging - average voltage once running, kept when the engine stops.
//
// Frames arrive a few times per second, so a very short crank may show no
// cranking frame at all: crank_min_v is NaN then ("not captured").
class BatteryMonitor
{
public:
    static constexpr std::size_t HISTORY = 8;
    static constexpr uint16_t RUNNING_RPM = 400;
    static constexpr float START_CONFIRM_S = 2.0f;     // running this long = started
    static constexpr float ATTEMPT_TIMEOUT_S = 15.0f;  // off this long = attempt abandoned
    static constexpr float RESTING_SETTLE_S = 2.0f;    // after key-on (fuel pump prime)
    static constexpr float CHARGE_SETTLE_S = 30.0f;    // surface charge / alternator ramp
    static constexpr float CHARGE_WARN_S = 60.0f;      // judge charging after this long

    // Thresholds (12 V lead-acid).
    static constexpr float RESTING_GOOD_V = 12.4f, RESTING_WEAK_V = 12.2f;
    static constexpr float CRANK_GOOD_V = 10.0f, CRANK_WEAK_V = 9.6f;
    static constexpr float CHARGE_GOOD_V = 13.4f, CHARGE_WEAK_V = 13.0f, CHARGE_HIGH_V = 14.9f;

    enum class Phase : uint8_t { UNKNOWN, OFF, CRANKING, RUNNING };
    enum class Verdict : uint8_t { NONE, GOOD, WEAK, BAD, HIGH };

    // Warning bits (a notice the driver has not dismissed yet).
    static constexpr uint8_t WARN_BATTERY = 0x01;   // weak start or low resting voltage
    static constexpr uint8_t WARN_CHARGING = 0x02;  // charging too low or too high

    struct Start
    {
        float resting_v = std::numeric_limits<float>::quiet_NaN();
        float crank_min_v = std::numeric_limits<float>::quiet_NaN();
        float charging_v = std::numeric_limits<float>::quiet_NaN();
    };
    using History = std::array<Start, HISTORY>; // newest first

    struct Snapshot
    {
        Phase phase = Phase::UNKNOWN;
        float live_v = std::numeric_limits<float>::quiet_NaN();
        float resting_v = std::numeric_limits<float>::quiet_NaN();  // now, or before the last start
        float charging_v = std::numeric_limits<float>::quiet_NaN(); // this run, once settled
        Verdict resting = Verdict::NONE;
        Verdict crank = Verdict::NONE;
        Verdict charging = Verdict::NONE;
        History history { };
        uint8_t history_count = 0;
        uint8_t pending = 0;            // WARN_* not yet acknowledged
    };

    // Returns true when the start history changed (caller persists it).
    bool update(int64_t now_us, uint16_t rpm, float volts);
    // No frames any more (key off?). Returns true when the history changed.
    bool link_lost();

    Snapshot snapshot() const;
    void acknowledge() { pending_ = 0; }

    const History &history() const { return history_; }
    std::size_t history_count() const { return history_count_; }
    void set_history(const History &history, std::size_t count);

    static Verdict resting_verdict(float v);
    static Verdict crank_verdict(float v);
    static Verdict charging_verdict(float v);

private:
    bool finish_run();
    void push(const Start &start);

    Phase phase_ = Phase::UNKNOWN;
    int64_t last_us_ = 0;
    float live_v_ = std::numeric_limits<float>::quiet_NaN();

    // Engine off.
    int64_t off_since_us_ = 0;
    float resting_ema_v_ = std::numeric_limits<float>::quiet_NaN();
    float resting_v_ = std::numeric_limits<float>::quiet_NaN(); // settled reading

    // Start attempt (from the first non-zero rpm until confirmed running).
    bool attempt_ = false;
    bool saw_crank_ = false;
    float attempt_resting_v_ = std::numeric_limits<float>::quiet_NaN();
    float attempt_min_v_ = std::numeric_limits<float>::quiet_NaN();

    // Running.
    int64_t running_since_us_ = 0;
    bool run_recorded_ = false;   // this run has a Start entry in history_[0]
    float charge_ema_v_ = std::numeric_limits<float>::quiet_NaN();
    bool charge_judged_ = false;

    History history_ { };
    std::size_t history_count_ = 0;
    uint8_t pending_ = 0;
};
