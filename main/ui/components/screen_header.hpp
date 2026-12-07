
#pragma once

#include "lvgl.h"
#include "theme.hpp"

class ScreenHeader
{
public:
    static constexpr lv_coord_t HEIGHT = 28;

    void create(lv_obj_t *parent, const Theme &theme);

    void set_wifi_status(bool connected, const Theme &theme);
    void set_sd_status(bool mounted, const Theme &theme);

    void apply_theme(const Theme &theme);

private:
    lv_obj_t *logo_ = nullptr;
    lv_obj_t *logo_r_ = nullptr;
    lv_obj_t *wifi_icon_ = nullptr;
    lv_obj_t *sdcard_icon_ = nullptr;
    lv_obj_t *separator_ = nullptr;

    bool wifi_connected_ = false;
    bool sd_mounted_ = false;
};
