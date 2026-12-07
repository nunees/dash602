#pragma once

#include <cstdint>
#include <limits>

// Read-only estimate based on commanded injector pulse width.
// Does not drive any ECU or injector hardware.
class FuelCalculator final
{
public:
    struct Config
    {
        // Uncalibrated by default: no fabricated consumption values.
        float injector_flow_cc_min = 0.0f;
        float injections_per_rev = 0.0f;
        uint8_t injector_count = 4;
    };

    FuelCalculator() = default;
    explicit FuelCalculator(const Config &config) { configure(config); }

    // Returns false unless all calibration fields are plausible.
    bool configure(const Config &config);
    bool is_calibrated() const;
    Config config() const { return config_; }

    // NaN when not calibrated or input invalid; zero for engine-off or
    // commanded injection cut-off when valid calibration exists.
    float liters_per_hour(float injector_pulse_ms, float engine_rpm) const;
    static float instantaneous_kml(float speed_kmh, float fuel_lph);

    // Backwards-compatible aliases for the earlier FuelCalculator example.
    float calculate_lph(float injector_ms, uint16_t rpm) const
    {
        return liters_per_hour(injector_ms, static_cast<float>(rpm));
    }
    float calculate_instant_kml(float speed_kmh, float fuel_lph) const
    {
        return instantaneous_kml(speed_kmh, fuel_lph);
    }

private:
    Config config_{};
};
