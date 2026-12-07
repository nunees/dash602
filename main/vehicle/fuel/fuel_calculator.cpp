#include "fuel_calculator.hpp"

#include <cmath>

namespace {
float unavailable()
{
    return std::numeric_limits<float>::quiet_NaN();
}
}

bool FuelCalculator::configure(const Config &config)
{
    if (!std::isfinite(config.injector_flow_cc_min) ||
        !std::isfinite(config.injections_per_rev) ||
        config.injector_flow_cc_min <= 0.0f ||
        config.injector_flow_cc_min > 1500.0f ||
        config.injections_per_rev <= 0.0f ||
        config.injections_per_rev > 4.0f ||
        config.injector_count == 0 || config.injector_count > 12)
    {
        return false;
    }
    config_ = config;
    return true;
}

bool FuelCalculator::is_calibrated() const
{
    return config_.injector_flow_cc_min > 0.0f &&
           config_.injections_per_rev > 0.0f &&
           config_.injector_count > 0;
}

float FuelCalculator::liters_per_hour(float injector_pulse_ms,
                                      float engine_rpm) const
{
    if (!is_calibrated() || !std::isfinite(injector_pulse_ms) ||
        !std::isfinite(engine_rpm) || injector_pulse_ms < 0.0f ||
        injector_pulse_ms > 100.0f || engine_rpm < 0.0f ||
        engine_rpm > 12000.0f)
    {
        return unavailable();
    }
    if (engine_rpm == 0.0f || injector_pulse_ms == 0.0f)
        return 0.0f;

    // ms * RPM * injectors * (cc/min) * injections/rev / 1e6 => L/h.
    return injector_pulse_ms * engine_rpm *
           static_cast<float>(config_.injector_count) *
           config_.injector_flow_cc_min *
           config_.injections_per_rev / 1000000.0f;
}

float FuelCalculator::instantaneous_kml(float speed_kmh, float fuel_lph)
{
    if (!std::isfinite(speed_kmh) || !std::isfinite(fuel_lph) ||
        speed_kmh <= 5.0f || speed_kmh > 250.0f || fuel_lph <= 0.01f)
        return unavailable();
    return speed_kmh / fuel_lph;
}
