#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"
#include "ecu_decoder.hpp"
#include "dashboard_view.hpp"

// Main cluster: a 270-degree RPM arc wrapped around the speed readout,
// gauge tiles on both sides and a bottom strip with consumption.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK      [ MOTOR ON ]          SD  WiFi  |
//  | +------+      .-~~~~~~~-.             +------+   |
//  | | AGUA |    /  2  3  4  5 \           | TPS  |   |
//  | +------+   | 1    88    6 |           +------+   |
//  | | BAT  |   | 0   km/h   7 |           |  AR  |   |
//  | +------+     2350 rpm                 +------+   |
//  |              alvo 975 rpm                        |
//  | [ MAP ] [ INJ. ] [  O2  ] [ CONSUMO ]            |
//  +--------------------------------------------------+
// The CLASSIC dashboard (see DashboardView).
class DashboardScreen final : public DashboardView
{
public:
    explicit DashboardScreen(ThemeManager &theme_manager)
        : theme_manager_(theme_manager) {}

    // All methods: LVGL task or LVGL lock held.
    void create() override;
    void destroy() override;
    void update(const EcuMeasurements &measurements) override;
    // false blanks every value so a lost link never shows frozen readings.
    void set_online(bool online) override;
    // NaN = unavailable. km/l is shown while moving, L/h when stopped.
    void set_consumption(float instant_kml, float fuel_lph) override;
    lv_obj_t *get_screen() const override;

private:
    // WARMUP: running with a cold engine; COLD_REV: and revving past the limit.
    enum class Status : uint8_t { NONE, OFFLINE, READY, RUNNING, SHIFT, WARMUP, COLD_REV };

    ThemeManager &theme_manager_;

    lv_obj_t *screen_ = nullptr;
    lv_obj_t *rpm_arc_ = nullptr;
    lv_obj_t *speed_label_ = nullptr;
    lv_obj_t *speed_unit_ = nullptr;
    lv_obj_t *rpm_label_ = nullptr;
    // Desired idle RPM (frame byte 26): a marker on the arc and a caption.
    lv_obj_t *target_arc_ = nullptr;
    lv_obj_t *target_label_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    lv_obj_t *link_icon_ = nullptr;
    // "ECU not found" alert over the bottom strip, shown while offline.
    lv_obj_t *ecu_alert_ = nullptr;

    GaugeTile coolant_;
    GaugeTile battery_;
    GaugeTile throttle_;
    GaugeTile intake_;
    GaugeTile map_;
    GaugeTile injection_;
    GaugeTile oxygen_;
    GaugeTile consumption_;

    bool online_ = false;
    bool has_online_state_ = false;
    uint16_t speed_kmh_ = 0;
    uint16_t rpm_ = 0;
    uint16_t target_rpm_ = 0xFFFF; // last painted target; 0xFFFF = none yet
    uint32_t arc_color_ = 0xFFFFFFFF;
    Status status_ = Status::NONE;
    WarmupTracker warmup_;

    void build_gauge(const Theme &theme);
    void build_ecu_alert(const Theme &theme);
    void set_ecu_alert(bool visible);
    void set_status(Status status);
    void show_offline();
    void set_target(uint16_t desired_rpm);
};
