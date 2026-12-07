#pragma once

#include "fuel_calculator.hpp"

// Injector static flow in cc/min.
// Bosch EV6-C 0 280 156 298 (GM 93345364): 116 g/min at 3 bar.
// 116 g/min / ~0.74 g/ml (gasoline) = ~157 cc/min.
#define INJETOR_CC 157

// Vehicle fuel-system constants used by the consumption estimate.
// Without a calibration, FuelCalculator returns NaN and every consumption
// value on the Fuel screen stays at "--".
namespace FuelProfile
{
    // Injector static flow (cc/min), from config/device.hpp.
    constexpr float INJECTOR_FLOW_CC_MIN = static_cast<float>(INJETOR_CC);

    constexpr uint8_t INJECTOR_COUNT = 4;

    // Sequential injection: each injector fires once per engine cycle
    // (two crank revolutions). Confirmed on the car: with 1.0 (bank mode)
    // the estimate was double the pump figure; 0.5 matches.
    constexpr float INJECTIONS_PER_REV = 0.5f;

    // Chevrolet Corsa 1997 Super 1.0 MPFI spec sheet: 46 L tank (same
    // default as CorsairSettings::tank_capacity_liters).
    constexpr float TANK_CAPACITY_L = 46.0f;

    // Rated consumption from the same spec sheet (gasoline). Only a last
    // resort for the range estimate, before a full-to-full refuel measures
    // the real figure or a trip is long enough for its own average.
    constexpr float RATED_CITY_KML = 12.8f;
    constexpr float RATED_HIGHWAY_KML = 15.1f;

    // calibration = measured / estimated litres (Settings > CAL. CONS.).
    // Fuel flow is linear in injector flow, so scaling it scales every
    // consumption figure by the same factor.
    inline FuelCalculator::Config calculator_config(float calibration = 1.0f)
    {
        FuelCalculator::Config config{};
        config.injector_flow_cc_min = INJECTOR_FLOW_CC_MIN * calibration;
        config.injections_per_rev = INJECTIONS_PER_REV;
        config.injector_count = INJECTOR_COUNT;
        return config;
    }
} // namespace FuelProfile
