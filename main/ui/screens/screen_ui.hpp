#pragma once

#include <cstdint>
#include "lvgl.h"
#include "theme_manager.hpp"
#include "theme.hpp"
#include "ui_factory.hpp"

// Shared 320x240 visual primitives; calls must occur with the LVGL lock.
namespace CorsairUI {
inline lv_obj_t *base(const Theme &theme) {
    lv_obj_t *screen = lv_obj_create(nullptr);
    lv_obj_set_size(screen, 320, 240);
    lv_obj_set_style_bg_color(screen, lv_color_hex(theme.bg), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_radius(screen, 0, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}
inline lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       uint32_t color, int x, int y, int width = 0) {
    lv_obj_t *v = UiFactory::create_label(parent, text, font, color);
    lv_obj_set_pos(v, x, y);
    if (width > 0) { lv_obj_set_width(v, width); lv_label_set_long_mode(v, LV_LABEL_LONG_CLIP); }
    lv_obj_add_flag(v, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return v;
}
inline lv_obj_t *card(lv_obj_t *parent, const Theme &theme, int x, int y, int w, int h) {
    lv_obj_t *v = UiFactory::create_card(parent, x, y, w, h, theme.surface, theme.surface_alt);
    lv_obj_set_style_pad_all(v, 0, 0);
    lv_obj_remove_flag(v, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(v, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return v;
}
inline void header(lv_obj_t *screen, const Theme &theme, const char *subtitle) {
    // Top-left is reserved for the shared HeaderStatus icons.
    auto *s = label(screen, subtitle, &lv_font_montserrat_12, theme.text_secondary, 167, 8, 145);
    lv_obj_set_style_text_align(s, LV_TEXT_ALIGN_RIGHT, 0);
    auto *line = lv_obj_create(screen);
    lv_obj_set_pos(line, 9, 26);
    lv_obj_set_size(line, 302, 1);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_bg_color(line, lv_color_hex(theme.accent_secondary), 0);
    lv_obj_add_flag(line, LV_OBJ_FLAG_GESTURE_BUBBLE);
}
inline bool valid(float value, float min_value, float max_value) {
    return __builtin_isfinite(value) && value >= min_value && value <= max_value;
}
inline void gesture(lv_obj_t *obj) {
    if (obj) lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
}
}
