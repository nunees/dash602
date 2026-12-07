#pragma once

#include <limits>
#include "trip_computer.hpp"

// Copy-only snapshot; contains no LVGL or FreeRTOS objects.
struct FuelTripSnapshot
{
    TripComputer::Statistics trip{};
    float fuel_lph = std::numeric_limits<float>::quiet_NaN();
    float instant_kml = std::numeric_limits<float>::quiet_NaN();
    float injector_pulse_ms = std::numeric_limits<float>::quiet_NaN();
    bool calibrated = false;
    bool telemetry_fresh = false;
};
