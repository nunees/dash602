#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "mixture_map.hpp"
#include "theme_manager.hpp"

// RPM x MAP table, like a programmable-ECU fuel map, built from warm-engine
// driving. Views: BLM (long-term trim, 128 = neutral: + means the ECU adds
// fuel because the engine runs lean), O2 RICO (share of time the narrowband
// read rich; ~50 % is healthy closed loop) and TEMPO (where you drive).
// The live cell is outlined.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC                    MIXTURE / BLM  |
//  | 95+ [  ][  ][  ][  ][  ][  ][  ][  ]              |
//  |  .. [  ][+2][+1][  ][  ][  ][  ][  ]              |
//  |  35 [-1][ 0][+3][+5][  ][  ][  ][  ]              |
//  |     <1k 1.5 2.0 2.5 3.0 3.5 4.5 4.5+  rpm         |
//  | 2.0k / 50 kPa   BLM 131 (+3)  rico 48%  1m 12s    |
//  | [ BLM ] [ O2 RICO ] [ TEMPO ] [ ZERAR ]           |
//  +--------------------------------------------------+
class MixtureScreen
{
public:
    enum class View : uint8_t { BLM, RICH, TIME, COUNT };
    using ResetCallback = void (*)(void *context);

    explicit MixtureScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    // Under the LVGL lock; only while visible (cheap no-op otherwise).
    void update(const MixtureMap::Grid &grid, int live_cell);
    void set_reset_callback(ResetCallback callback, void *context);
    lv_obj_t *get_screen() const { return screen_; }

private:
    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    std::array<lv_obj_t *, MixtureMap::CELLS> cells_ { };
    std::array<lv_obj_t *, static_cast<std::size_t>(View::COUNT)> view_buttons_ { };
    lv_obj_t *reset_button_ = nullptr;
    lv_obj_t *reset_label_ = nullptr;
    lv_obj_t *info_ = nullptr;
    View view_ = View::BLM;
    MixtureMap::Grid grid_ { };
    int live_ = -1;
    bool has_grid_ = false;
    uint32_t reset_armed_at_ = 0; // lv_tick of the first ZERAR tap, 0 = idle
    ResetCallback reset_callback_ = nullptr;
    void *reset_context_ = nullptr;

    void render();
    void render_cell(std::size_t index);
    void render_info();
    void style_buttons();
    static void on_view(lv_event_t *event);
    static void on_reset(lv_event_t *event);
};
