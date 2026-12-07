#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "dashboard_view.hpp"
#include "gear_estimator.hpp"
#include "theme_manager.hpp"

// The RACE dashboard: a segmented shift-light bar, big digital rpm and
// speed with session peaks, and a grid of eight engine values whose cells
// turn red when out of range. Only data the ECU reports.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC      ( MOTOR ON )                |
//  | [||||||||||||||||||||||||||||....] shift lights  |
//  |  0    1    2    3    4    5    6    7            |
//  | +RPM------MAX 6450-+ +KM/H---MAX 142+            |
//  | | [3]        4250  | |        128   |            |
//  | +------------------+ +--------------+            |
//  | [MOTOR C] [AR C   ] [LAMBDA ] [SONDA V]          |
//  | [BAT V  ] [MAP kPa] [TPS %  ] [AVANCO ]          |
//  +--------------------------------------------------+
// From SHIFT_RPM the lit bar and the screen border flash red. [3] is the
// engaged gear from speed / rpm ("-" with the clutch in or stopped).
class RaceDashboardScreen final : public DashboardView
{
public:
    explicit RaceDashboardScreen(ThemeManager &theme) : theme_(theme) {}

    void create() override;
    void destroy() override;
    void update(const EcuMeasurements &measurements) override;
    void set_online(bool online) override;
    void set_consumption(float instant_kml, float fuel_lph) override;
    lv_obj_t *get_screen() const override { return screen_; }

private:
    static constexpr std::size_t SEGMENTS = 28;   // 250 rpm each, 0..7000
    static constexpr std::size_t CELLS = 8;
    static constexpr uint32_t FLASH_MS = 110;

    enum class Status : uint8_t { NONE, OFFLINE, READY, RUNNING, SHIFT, WARMUP, COLD_REV };
    enum class Level : uint8_t { NORMAL, COLD, LEAN, RICH, IDEAL, WARN, ALERT };

    struct Cell
    {
        lv_obj_t *box = nullptr;
        lv_obj_t *caption = nullptr;
        lv_obj_t *value = nullptr;
        Level level = Level::NORMAL;
        bool styled = false;
    };

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    std::array<lv_obj_t *, SEGMENTS> segments_ { };
    lv_obj_t *rpm_value_ = nullptr;
    lv_obj_t *gear_box_ = nullptr;
    lv_obj_t *gear_label_ = nullptr;
    lv_obj_t *rpm_peak_ = nullptr;
    lv_obj_t *rpm_target_ = nullptr; // desired idle RPM (frame byte 26)
    lv_obj_t *speed_value_ = nullptr;
    lv_obj_t *speed_peak_ = nullptr;
    lv_obj_t *ecu_alert_ = nullptr;
    std::array<Cell, CELLS> cells_ { };
    lv_timer_t *flash_timer_ = nullptr;

    bool online_ = false;
    bool has_online_state_ = false;
    Status status_ = Status::NONE;
    uint16_t rpm_ = 0;
    int lit_ = -1;            // segments lit at the last paint
    bool shift_ = false;      // at or above SHIFT_RPM
    bool flash_on_ = false;
    uint16_t peak_rpm_ = 0;   // this power-on session
    uint16_t peak_speed_ = 0;
    WarmupTracker warmup_;
    // Survives destroy(): what it learned about the car is kept.
    GearEstimator gear_;
    uint32_t last_update_tick_ = 0;
    uint8_t shown_gear_ = 0xFF;

    void build_bar(const Theme &t);
    void build_cell(Cell &cell, const Theme &t, int x, int y, const char *caption, const lv_font_t *font);
    void build_ecu_alert(const Theme &t);
    void paint_bar();
    void set_status(Status status);
    void show_gear(uint8_t gear);
    void set_cell(Cell &cell, const char *text, Level level);
    void show_offline();
    static void on_flash(lv_timer_t *timer);
};
