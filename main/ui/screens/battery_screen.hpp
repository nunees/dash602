#pragma once

#include <cstdint>

#include "lvgl.h"
#include "battery_monitor.hpp"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"

// Battery and charging check.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC   ( MOTOR LIGADO )       BATERIA |
//  | 14.1 V              Carregando                   |
//  |                     ideal 13.4 - 14.8 V          |
//  | +REPOUSO BOA-+ +PARTIDA BOA-+ +CARGA OK----+     |
//  | | 12.6 V     | | 10.4 V     | | 14.1 V     |     |
//  | PARTIDAS (V MIN, ANTIGA -> RECENTE)              |
//  | |  ||  ||  ||  ||  ||  ||  ||  |                 |
//  +--------------------------------------------------+
class BatteryScreen
{
public:
    explicit BatteryScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    // Frees every LVGL object of this page; create() builds it again.
    void destroy();
    // online = fresh ECU data. Under the LVGL lock, while visible.
    void update(const BatteryMonitor::Snapshot &snapshot, bool online);
    lv_obj_t *get_screen() const { return screen_; }

private:
    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    lv_obj_t *live_label_ = nullptr;
    lv_obj_t *state_label_ = nullptr;
    lv_obj_t *hint_label_ = nullptr;
    lv_obj_t *chart_ = nullptr;
    lv_chart_series_t *series_ = nullptr;
    lv_obj_t *chart_empty_ = nullptr;
    GaugeTile resting_;
    GaugeTile crank_;
    GaugeTile charging_;
    BatteryMonitor::History shown_history_ { };
    int shown_count_ = -1;

    void render_tiles(const BatteryMonitor::Snapshot &s);
    void render_chart(const BatteryMonitor::Snapshot &s);
};
