#pragma once

#include <cstdint>
#include "lvgl.h"
#include "theme_manager.hpp"

// Boot screen. Flat styling only (no shadows/gradients/opacity) so each
// progress step redraws just a few small areas over SPI.
class SplashScreen
{
public:
    explicit SplashScreen(ThemeManager &theme) : theme_(theme) {}

    void create();
    void show();

    void set_status(const char *status);
    void set_progress(int progress);

    // next_screen != nullptr: fade to it and auto-delete the splash.
    // nullptr: delete the splash now if another screen is already active
    // (call after ScreenManager::init()), freeing its LVGL memory.
    void finish(lv_obj_t *next_screen);

    lv_obj_t *get_screen() const;

private:
    static constexpr const char *TAG = "SPLASH_SCREEN";

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_label_ = nullptr;
    lv_obj_t *percent_label_ = nullptr;
    lv_obj_t *progress_bar_ = nullptr;
    int progress_ = -1;

    void forget();
};
