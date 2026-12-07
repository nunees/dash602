#pragma once
#include <cstdint>
#include <limits>
#include "lvgl.h"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"

struct EngineData {
    float ignition_advance_deg = std::numeric_limits<float>::quiet_NaN();
    float o2_integrator = std::numeric_limits<float>::quiet_NaN();
    float blm = std::numeric_limits<float>::quiet_NaN();
    float iac_steps = std::numeric_limits<float>::quiet_NaN();
    float baro_kpa = std::numeric_limits<float>::quiet_NaN();
    float intake_temp_c = std::numeric_limits<float>::quiet_NaN();
    bool ecu_online = false;
    bool telemetry_fresh = false;
    bool engine_running = false;
};

// Engine internals, same visual language as Dashboard / Fuel.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK      ( MOTOR ON )      ENGINE / LIVE |
//  |    .-~~~~~~~-.           +--------------------+  |
//  |   /  AVANCO   \          | INTEG. O2   +12    |  |
//  |  |   14.5     |          |  ----|=====        |  |
//  |  |   graus    |          +--------------------+  |
//  |   \-10     50/           | BLM         -3     |  |
//  |                          |      ==|----       |  |
//  | [M. LENTA] [PRESSAO] [AR ADM.] [ECU]             |
//  +--------------------------------------------------+
// Trims are centre-zero bars: 128 = no correction, right = adding fuel.
class EngineScreen {
public:
    explicit EngineScreen(ThemeManager &theme) : theme_(theme) {}
    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    void update(const EngineData &data);
    lv_obj_t *get_screen() const { return screen_; }
private:
    enum class Status : uint8_t { NONE, OFFLINE, NO_DATA, STOPPED, RUNNING };

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *ring_ = nullptr;
    lv_obj_t *advance_label_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    GaugeTile integrator_, blm_;
    GaugeTile iac_, baro_, air_, ecu_;
    uint32_t ring_color_ = 0xFFFFFFFF;
    Status status_ = Status::NONE;

    // update() runs every 250 ms; skip LVGL work when nothing changed.
    EngineData last_ { };
    bool has_last_ = false;
    static bool same(const EngineData &a, const EngineData &b);
    void set_status(Status status);
};
