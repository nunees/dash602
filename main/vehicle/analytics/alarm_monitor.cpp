#include "alarm_monitor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "dtc_raw_flags.hpp"

namespace {
bool valid(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }

constexpr float COOLANT_HOT_C = 105.0f, COOLANT_HOT_CLEAR_C = 100.0f;
constexpr uint16_t OVER_REV_RPM = 6200, OVER_REV_CLEAR_RPM = 6000;
constexpr uint16_t RUNNING_RPM = 800;
constexpr float LOW_CHARGE_V = 12.5f, LOW_CHARGE_CLEAR_V = 12.9f;
constexpr float HIGH_VOLTAGE_V = 15.2f, HIGH_VOLTAGE_CLEAR_V = 14.8f;
constexpr float LEAN_TPS = 70.0f, LEAN_TPS_CLEAR = 60.0f;
constexpr uint16_t LEAN_RPM = 2500;
constexpr float LEAN_O2_V = 0.60f, LEAN_O2_CLEAR_V = 0.70f;
constexpr float FAN_CHECK_C = 103.0f, FAN_CHECK_CLEAR_C = 98.0f;
} // namespace

void AlarmMonitor::reset()
{
    pending_ = { };
    active_ = 0;
    has_baseline_ = false;
}

void AlarmMonitor::step(Alarm alarm, bool trigger, bool clear, uint32_t hold_ms, int64_t now_us)
{
    const uint8_t b = bit(alarm);
    Timer &timer = pending_[static_cast<std::size_t>(alarm)];
    if (active_ & b)
    {
        if (clear)
        {
            active_ &= static_cast<uint8_t>(~b);
            timer.since_us = 0;
        }
        return;
    }
    if (!trigger)
    {
        timer.since_us = 0;
        return;
    }
    if (timer.since_us == 0)
        timer.since_us = now_us;
    if (now_us - timer.since_us >= static_cast<int64_t>(hold_ms) * 1000)
        active_ |= b;
}

uint8_t AlarmMonitor::update(const TelemetryFrame &f)
{
    const EcuMeasurements &m = f.m;
    const int64_t now = f.time_us;

    if (valid(m.coolant, -40.0f, 150.0f))
        step(Alarm::COOLANT_HOT, m.coolant >= COOLANT_HOT_C, m.coolant < COOLANT_HOT_CLEAR_C, 2000, now);

    step(Alarm::OVER_REV, m.rpm >= OVER_REV_RPM, m.rpm < OVER_REV_CLEAR_RPM, 300, now);

    if (valid(m.battery_voltage, 5.0f, 25.0f))
    {
        const bool running = m.rpm >= RUNNING_RPM;
        step(Alarm::LOW_CHARGE, running && m.battery_voltage < LOW_CHARGE_V,
             !running || m.battery_voltage > LOW_CHARGE_CLEAR_V, 5000, now);
        step(Alarm::HIGH_VOLTAGE, m.battery_voltage > HIGH_VOLTAGE_V,
             m.battery_voltage < HIGH_VOLTAGE_CLEAR_V, 3000, now);
    }

    if (valid(m.throttle, 0.0f, 100.0f) && valid(m.oxygen, 0.0f, 1.2f))
    {
        const bool load = m.throttle >= LEAN_TPS && m.rpm >= LEAN_RPM;
        step(Alarm::LEAN_LOAD, load && m.oxygen < LEAN_O2_V,
             m.throttle < LEAN_TPS_CLEAR || m.oxygen > LEAN_O2_CLEAR_V, 700, now);
    }

    if (m.fan_known && valid(m.coolant, -40.0f, 150.0f))
        step(Alarm::FAN_FAILURE, m.coolant >= FAN_CHECK_C && !m.fan_on,
             m.fan_on || m.coolant < FAN_CHECK_CLEAR_C, 8000, now);

    DtcRawFlags::Bytes flags { };
    if (DtcRawFlags::extract(f.raw, flags))
    {
        if (!has_baseline_)
        {
            std::copy(flags.begin(), flags.end(), fault_baseline_.begin());
            has_baseline_ = true;
        }
        bool fresh = false;
        for (std::size_t i = 0; i < flags.size(); ++i)
        {
            fresh |= (flags[i] & ~fault_baseline_[i]) != 0;
            // A stored code that clears is forgotten, so if it returns it alarms.
            fault_baseline_[i] &= flags[i];
        }
        step(Alarm::ECU_FAULT, fresh, !fresh, 2000, now); // ignore one-frame status-bit blips
    }
    return active_;
}

const char *AlarmMonitor::name(Alarm alarm)
{
    switch (alarm)
    {
        case Alarm::COOLANT_HOT:  return "AGUA QUENTE";
        case Alarm::OVER_REV:     return "GIRO ALTO";
        case Alarm::LOW_CHARGE:   return "SEM CARGA";
        case Alarm::HIGH_VOLTAGE: return "TENSAO ALTA";
        case Alarm::LEAN_LOAD:    return "MISTURA POBRE";
        case Alarm::FAN_FAILURE:  return "VENTOINHA";
        case Alarm::ECU_FAULT:    return "NOVA FALHA ECU";
        default:                  return "ALARME";
    }
}

bool AlarmMonitor::describe(Alarm alarm, const EcuMeasurements &m, char *out, std::size_t size)
{
    switch (alarm)
    {
        case Alarm::COOLANT_HOT:
        case Alarm::FAN_FAILURE:
            std::snprintf(out, size, "%.0f\xC2\xB0" "C", static_cast<double>(m.coolant));
            return true;
        case Alarm::OVER_REV:
            std::snprintf(out, size, "%u rpm", static_cast<unsigned>(m.rpm));
            return true;
        case Alarm::LOW_CHARGE:
        case Alarm::HIGH_VOLTAGE:
            std::snprintf(out, size, "%.1f V", static_cast<double>(m.battery_voltage));
            return true;
        case Alarm::LEAN_LOAD:
            std::snprintf(out, size, "O2 %.2f V", static_cast<double>(m.oxygen));
            return true;
        default:
            return false;
    }
}
