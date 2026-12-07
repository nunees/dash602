
#pragma once

#include <cstdint>
#include "lvgl.h"
#include "theme.hpp"

class UiFactory
{
public:
    static lv_obj_t *create_screen(lv_coord_t width, lv_coord_t height, const Theme &theme);

    static lv_obj_t *create_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_coord_t height, uint32_t background_color, uint32_t border_color);

    static lv_obj_t *create_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);

    static lv_obj_t *create_separator(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, uint32_t color);
};
