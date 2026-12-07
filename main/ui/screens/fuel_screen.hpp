#pragma once

#include <cstddef>
#include <cstdint>

#include "lvgl.h"
#include "fuel_tank.hpp"
#include "gauge_tile.hpp"
#include "refuel_panel.hpp"
#include "theme_manager.hpp"

// Fuel / trip view, same visual language as the dashboard.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK     ( ECONOMICO )        FUEL / TRIP |
//  |    .-~~~~~~~~-.          +--------------------+  |
//  |   /    MEDIA    \        | CONSUMIDO  12%     |  |
//  |  |    12.4       |       | 5.52 L  ======     |  |
//  |  |    km/l       |       +--------------------+  |
//  |   \ 0        20 /        | INSTANTANEO        |  |
//  |                          | 14.2 km/l ======   |  |
//  | [VIAGEM] [L/100KM] [AUTONOMIA] [MOTOR]           |
//  +--------------------------------------------------+
// The ring shows instant km/l; the bright tick on it marks the trip average.
// The top tile shows the estimated tank level once a refuel is registered
// (CONSUMIDO before that); tapping it opens the refuel panel.
class FuelScreen
{
public:
    explicit FuelScreen(ThemeManager &theme_manager);

    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    lv_obj_t *get_screen() const;

    // Units: km, L, km/L, milliseconds, and seconds.
    // UINT16_MAX means range unavailable; invalid float inputs use NaN.
    // fuel_used_liters: fuel consumed on this trip (no tank-level sensor);
    // shown as a percentage of tank_capacity_liters.
    void update(uint16_t autonomy,
                float fuel_used_liters,
                float average_consumption,
                float instant_consumption,
                float tank_capacity_liters,
                float trip_distance,
                float injector_pulse_ms,
                uint32_t engine_running_seconds);

    // Fuel flow estimate (L/h); NaN = unavailable. Call after update(),
    // with the LVGL lock held. Shown in place of km/l while stopped.
    void set_fuel_rate(float liters_per_hour);

    // Estimated tank level and real km/l; may be called while the page is
    // not built. Used by the next update().
    void set_tank(const FuelTank::Snapshot &tank) { tank_ = tank; }
    void set_refuel_callback(RefuelPanel::SubmitCallback callback, void *context)
    {
        refuel_callback_ = callback;
        refuel_context_ = context;
    }

private:
    enum class Rating : uint8_t { NONE, NO_DATA, STOPPED, ECO, NORMAL, HIGH };

    ThemeManager &theme_manager_;

    lv_obj_t *screen_ = nullptr;
    lv_obj_t *ring_ = nullptr;
    lv_obj_t *average_marker_ = nullptr;
    lv_obj_t *average_label_ = nullptr;
    lv_obj_t *average_unit_ = nullptr;
    lv_obj_t *rating_pill_ = nullptr;

    GaugeTile consumed_;
    GaugeTile instant_;
    GaugeTile trip_;
    GaugeTile per100_;
    GaugeTile range_;
    GaugeTile engine_time_;

    float instant_kml_ = 0.0f;   // NaN when unavailable (set by update)
    float average_kml_ = 0.0f;
    uint32_t ring_color_ = 0xFFFFFFFF;
    int32_t marker_angle_ = -1000;
    Rating rating_ = Rating::NONE;
    FuelTank::Snapshot tank_ { };
    RefuelPanel refuel_;
    RefuelPanel::SubmitCallback refuel_callback_ = nullptr;
    void *refuel_context_ = nullptr;

    void set_rating(Rating rating);
    void render_tank(float fuel_used_liters, float tank_capacity_liters);
    void render_range(float tank_capacity_liters, float trip_distance_km);
    static void on_tank_clicked(lv_event_t *event);
    void render_instant(float liters_per_hour);
};
