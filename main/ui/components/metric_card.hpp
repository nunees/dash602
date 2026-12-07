
#pragma once

#include <cstdint>
#include "lvgl.h"

class MetricCard
{
public:
    void create(
        lv_obj_t *parent,
        lv_coord_t x,
        lv_coord_t y,
        lv_coord_t width,
        lv_coord_t height,
        const char *title,
        const char *initial_value,
        uint32_t value_color,
        uint32_t background_color,
        uint32_t border_color,
        uint32_t title_color,
         const lv_font_t *title_font = nullptr, 
         const lv_font_t *value_font = nullptr
    );

    void set_value(const char *text);
    void set_color(uint32_t color);
    void set_title(const char *text);
    void set_icon(const char *symbol, uint32_t color);

    void center_content();

    lv_obj_t *get_object() const;

private:
    lv_obj_t *card_ = nullptr;
    lv_obj_t *title_ = nullptr;
    lv_obj_t *value_ = nullptr;
    lv_obj_t *icon_ = nullptr;
};
