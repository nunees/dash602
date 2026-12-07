#pragma once

#include <array>
#include <cstdint>

#include "telemetry_frame.hpp"

// Engine alarms evaluated on every frame. Each alarm needs its condition to
// hold for a minimum time before it fires and has a separate (hysteresis)
// condition to clear, so noisy readings never make it flap.
class AlarmMonitor
{
public:
    enum class Alarm : uint8_t
    {
        COOLANT_HOT,  // coolant >= 105 C
        OVER_REV,     // rpm >= 6200 (above the 6000 shift light)
        LOW_CHARGE,   // engine running, battery < 12.5 V: alternator not charging
        HIGH_VOLTAGE, // battery > 15.2 V: regulator fault
        LEAN_LOAD,    // TPS >= 70 %, rpm >= 2500, O2 < 0.60 V (WOT should read 0.8-0.9 V)
        FAN_FAILURE,  // coolant >= 103 C and the ECU fan output still off
        ECU_FAULT,    // the ECU reports a trouble code that was not there at connection
        COUNT
    };
    static constexpr std::size_t COUNT = static_cast<std::size_t>(Alarm::COUNT);
    static constexpr uint8_t bit(Alarm a) { return static_cast<uint8_t>(1u << static_cast<uint8_t>(a)); }

    // Returns the active-alarm bitmask after this frame.
    uint8_t update(const TelemetryFrame &frame);
    // Clears everything (link lost: no alarm can be trusted).
    void reset();

    uint8_t active() const { return active_; }
    // Short Portuguese label and the value that triggered it, e.g. "AGUA 107C".
    static const char *name(Alarm alarm);
    // Formats the current reading for the banner; returns false if none.
    static bool describe(Alarm alarm, const EcuMeasurements &m, char *out, std::size_t size);

private:
    struct Timer
    {
        int64_t since_us = 0; // condition true since (0 = not pending)
    };
    std::array<Timer, COUNT> pending_ { };
    uint8_t active_ = 0;
    // Fault flags already set when the link came up. Stored codes are shown
    // by the check-engine icon; only codes that appear later raise an alarm.
    std::array<uint8_t, 10> fault_baseline_ { };
    bool has_baseline_ = false;

    void step(Alarm alarm, bool trigger, bool clear, uint32_t hold_ms, int64_t now_us);
};
