#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "data_logger.hpp"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"

// Manual datalogger control. Recording goes to internal flash (touch stays
// on); PARAR exports to the SD card as CSV in one go (touch pauses during
// the export only, with progress shown here).
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC     ( GRAVANDO )      DATALOGGER  |
//  | [     ■  PARAR  (sessao 12)      ] [ RAW / ON ]  |
//  | +---------------------+  +---------------------+  |
//  | | TEMPO  04:12        |  | AMOSTRAS  2520      |  |
//  | +---------------------+  +---------------------+  |
//  | | MEMORIA INT. 12%  = |  | PARA O SD  1        |  |
//  | +---------------------+  +---------------------+  |
//  | LOG00011.CSV salvo no SD          [  MARCAR  ]    |
//  +--------------------------------------------------+
class DataloggerScreen
{
public:
    // RAW_ON / RAW_OFF: also save the full 47-byte packets (next recording).
    enum class Action : uint8_t { START, STOP, MARK, EXPORT, RAW_ON, RAW_OFF };
    using ActionCallback = void (*)(Action action, void *context);

    explicit DataloggerScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    // Under the LVGL lock while visible. online = fresh ECU data.
    void update(const DataLogger::Status &status, bool online);
    void set_action_callback(ActionCallback callback, void *context);
    lv_obj_t *get_screen() const { return screen_; }

private:
    enum class Pill : uint8_t { NONE, STARTING, IDLE, RECORDING, EXPORTING, NO_SIGNAL };

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *pill_ = nullptr;
    lv_obj_t *main_button_ = nullptr;
    lv_obj_t *main_label_ = nullptr;
    lv_obj_t *side_button_ = nullptr;
    lv_obj_t *side_label_ = nullptr;
    lv_obj_t *raw_button_ = nullptr;
    lv_obj_t *raw_label_ = nullptr;
    lv_obj_t *message_ = nullptr;
    GaugeTile time_, samples_, memory_, pending_;
    Pill pill_state_ = Pill::NONE;
    DataLogger::Status last_ { };
    bool has_last_ = false;
    bool last_online_ = false;
    ActionCallback callback_ = nullptr;
    void *context_ = nullptr;

    void set_pill(Pill pill);
    void render(const DataLogger::Status &s, bool online);
    static void on_main(lv_event_t *event);
    static void on_side(lv_event_t *event);
    static void on_raw(lv_event_t *event);
};
