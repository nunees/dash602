#pragma once

#include <cstdint>
#include "lvgl.h"
#include "theme.hpp"

// Compact instrument tile: small caption, large value and an optional thin
// level bar along the bottom. Setters skip unchanged values so a 250 ms
// refresh does not redraw idle tiles.
class GaugeTile
{
public:
    void create(lv_obj_t *parent, const Theme &theme, lv_coord_t x, lv_coord_t y,
                lv_coord_t width, lv_coord_t height, const char *title,
                const lv_font_t *value_font, bool with_bar);

    void set_value(const char *text, uint32_t color);
    // ratio 0..1 (clamped). Negative hides the fill (no data).
    void set_level(float ratio, uint32_t color);
    void set_unavailable(const char *text, uint32_t muted);
    // Turns the bar into a centre-zero balance bar (fills left or right).
    // Call once after create(); then use set_balance().
    void make_balance();
    // -1..+1 (clamped); 0 = centre. NaN hides the fill.
    void set_balance(float value, uint32_t color);
    // Changes the small caption (e.g. "CONSUMIDO  12%").
    void set_caption(const char *text);
    // The tile's card, e.g. to make it tappable.
    lv_obj_t *card() const { return card_; }

private:
    lv_obj_t *card_ = nullptr;
    lv_obj_t *caption_ = nullptr;
    lv_obj_t *value_ = nullptr;
    lv_obj_t *bar_ = nullptr;
    uint32_t value_color_ = 0xFFFFFFFF;
    uint32_t bar_color_ = 0xFFFFFFFF;
    int32_t level_ = -1;
};
