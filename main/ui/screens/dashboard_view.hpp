#pragma once

#include <cmath>
#include <cstdint>

#include "lvgl.h"
#include "ecu_decoder.hpp"

// Common face of the main page. ScreenManager keeps exactly one of these
// (CLASSIC or RACE, chosen in Settings > PAGINAS) and swaps them at run time.
class DashboardView
{
public:
    virtual ~DashboardView() = default;

    // All methods: LVGL task or LVGL lock held.
    virtual void create() = 0;
    // Frees every LVGL object (asynchronously); create() builds it again.
    virtual void destroy() = 0;
    virtual void update(const EcuMeasurements &measurements) = 0;
    // false blanks every value so a lost link never shows frozen readings.
    virtual void set_online(bool online) = 0;
    // NaN = unavailable. km/l while moving, L/h when stopped.
    virtual void set_consumption(float instant_kml, float fuel_lph) = 0;
    virtual lv_obj_t *get_screen() const = 0;
};

// Engine limits shared by both dashboards.
namespace DashboardLimits
{
constexpr uint16_t MAX_RPM = 7000;
constexpr uint16_t WARN_RPM = 5500;
constexpr uint16_t SHIFT_RPM = 6000;
constexpr uint16_t RUNNING_RPM = 400;
} // namespace DashboardLimits

// Warm-up reminder: keep revs low until the coolant is warm. Latched at
// WARM_C and released only below COLD_AGAIN_C, so it never flickers around
// one threshold.
class WarmupTracker
{
public:
    static constexpr float WARM_C = 65.0f;
    static constexpr float COLD_AGAIN_C = 50.0f;
    static constexpr uint16_t COLD_RPM_LIMIT = 3000;

    // true while the engine should still be treated as cold.
    bool update(float coolant_c)
    {
        if (!std::isfinite(coolant_c) || coolant_c < -40.0f || coolant_c > 150.0f)
            return false; // unknown coolant: no reminder
        if (coolant_c >= WARM_C) warm_ = true;
        else if (coolant_c < COLD_AGAIN_C) warm_ = false;
        return !warm_;
    }

private:
    bool warm_ = false;
};
