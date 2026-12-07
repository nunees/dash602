#pragma once

#include <cstdint>
#include "lvgl.h"
#include "corsair_settings.hpp"
#include "pages_panel.hpp"
#include "theme_manager.hpp"

// Edits a copy of the settings; the owner persists/applies them on SALVAR.
// All methods run in the LVGL task or with the LVGL lock held.
class SettingsScreen {
public:
    enum class SaveResult : uint8_t { FAILED, SAVED, RESTARTING };
    using SaveCallback = SaveResult (*)(const CorsairSettings &settings, void *context);
    // Live brightness preview while the mode/slider change (not persisted).
    using BrightnessCallback = void (*)(bool auto_mode, uint8_t percent, void *context);
    // Current backlight percentage, polled to animate the slider in AUTO.
    using LevelProvider = uint8_t (*)(void *context);

    explicit SettingsScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    // Sets both the edited and the "saved" baseline values.
    void set_config(const CorsairSettings &settings);
    CorsairSettings config() const { return config_; }
    void set_save_callback(SaveCallback callback, void *context = nullptr);
    void set_brightness_callback(BrightnessCallback callback, void *context = nullptr);
    // sensor_available = false locks the mode selector to MANUAL.
    void set_brightness_level_provider(LevelProvider provider, void *context, bool sensor_available);
    // May be called before create(); values are shown once the screen exists.
    void set_sd_status(bool mounted, const char *message = nullptr);
    void set_firmware_version(const char *version);
    lv_obj_t *get_screen() const { return screen_; }

private:
    enum class Adjust : uint8_t { TANK_DOWN = 1, TANK_UP, CAL_DOWN, CAL_UP };
    enum class SaveState : uint8_t { CLEAN, DIRTY, SAVED, FAILED, RESTARTING };

    ThemeManager &theme_;
    CorsairSettings config_ { };
    CorsairSettings saved_ { };
    SaveCallback save_callback_ = nullptr;
    void *save_context_ = nullptr;
    BrightnessCallback brightness_callback_ = nullptr;
    void *brightness_context_ = nullptr;
    LevelProvider level_provider_ = nullptr;
    void *level_context_ = nullptr;
    bool sensor_available_ = true;

    bool sd_mounted_ = false;
    char sd_message_[40] { };
    char firmware_[48] { };
    SaveState save_state_ = SaveState::CLEAN;

    lv_obj_t *screen_ = nullptr;
    lv_obj_t *theme_dropdown_ = nullptr;
    lv_obj_t *appearance_dropdown_ = nullptr;
    lv_obj_t *units_dropdown_ = nullptr;
    lv_obj_t *brightness_mode_dropdown_ = nullptr;
    lv_obj_t *brightness_slider_ = nullptr;
    lv_obj_t *brightness_label_ = nullptr;
    lv_obj_t *tank_label_ = nullptr;
    lv_obj_t *calibration_label_ = nullptr;
    lv_obj_t *sd_label_ = nullptr;
    lv_obj_t *fw_label_ = nullptr;
    lv_obj_t *save_button_ = nullptr;
    lv_obj_t *save_label_ = nullptr;
    lv_obj_t *hint_label_ = nullptr;
    lv_timer_t *level_timer_ = nullptr;
    PagesPanel pages_panel_;

    void refresh();
    void render_info();
    void render_save_state();
    void render_brightness();
    static void on_level_timer(lv_timer_t *timer);
    void mark_dirty();
    void style_dropdown(lv_obj_t *dropdown);
    static bool equal(const CorsairSettings &a, const CorsairSettings &b);
    static void on_change(lv_event_t *event);
    static void on_save(lv_event_t *event);
    static void on_adjust(lv_event_t *event);
    static void on_pages(lv_event_t *event);
    static void on_pages_done(const PageLayout::Order &order, uint16_t hidden, bool resume_last,
                              bool race_dashboard, void *context);
};
