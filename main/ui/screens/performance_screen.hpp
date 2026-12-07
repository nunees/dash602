#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "gauge_tile.hpp"
#include "performance_timer.hpp"
#include "theme_manager.hpp"

// Acceleration / braking timers, same visual language as the other pages.
// Runs start by themselves: stop the car for 0-100 / 400 m, cross 60 km/h
// for 60-100, brake from above 100 km/h for 100-0.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC     ( PRONTO )      PERFORMANCE   |
//  |      7.42 s                 0-100                 |
//  |                             62 km/h               |
//  | +---------------------+  +---------------------+  |
//  | | 0-100  rec 11.80    |  | 400 m  rec 18.2     |  |
//  | | 12.34 s             |  | 18.90 s  118 km/h   |  |
//  | +---------------------+  +---------------------+  |
//  | | 60-100 ...          |  | 100-0 ...           |  |
//  |                                  [ZERAR RECORDES] |
//  +--------------------------------------------------+
class PerformanceScreen
{
public:
    using ResetCallback = void (*)(void *context);

    explicit PerformanceScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    // online = fresh ECU data. Under the LVGL lock, while visible.
    void update(const PerformanceTimer::Snapshot &snapshot, bool online);
    void set_reset_callback(ResetCallback callback, void *context);
    lv_obj_t *get_screen() const { return screen_; }

private:
    enum class Status : uint8_t { NONE, OFFLINE, WAITING, READY, TIMING };

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    lv_obj_t *time_label_ = nullptr;
    lv_obj_t *test_label_ = nullptr;
    lv_obj_t *speed_label_ = nullptr;
    lv_obj_t *reset_button_ = nullptr;
    lv_obj_t *reset_label_ = nullptr;
    std::array<GaugeTile, PerformanceTimer::COUNT> tiles_ { };
    Status status_ = Status::NONE;
    uint32_t shown_results_ = UINT32_MAX;
    int8_t last_running_ = -1;
    uint32_t reset_armed_at_ = 0;
    ResetCallback reset_callback_ = nullptr;
    void *reset_context_ = nullptr;
    PerformanceTimer::Snapshot last_ { };

    void set_status(Status status);
    void render_tiles(const PerformanceTimer::Snapshot &s);
    void style_reset();
    static void on_reset(lv_event_t *event);
};
