#include "gauge_tile.hpp"

#include <cmath>
#include <cstring>

namespace {
constexpr int32_t BAR_STEPS = 100;
}

void GaugeTile::create(lv_obj_t *parent, const Theme &t, lv_coord_t x, lv_coord_t y,
                       lv_coord_t width, lv_coord_t height, const char *title,
                       const lv_font_t *value_font, bool with_bar)
{
    card_ = lv_obj_create(parent);
    lv_obj_set_pos(card_, x, y);
    lv_obj_set_size(card_, width, height);
    lv_obj_set_style_bg_color(card_, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(card_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card_, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_width(card_, 1, 0);
    lv_obj_set_style_radius(card_, 10, 0);
    lv_obj_set_style_pad_all(card_, 0, 0);
    lv_obj_set_style_shadow_width(card_, 0, 0);
    lv_obj_remove_flag(card_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card_, LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_obj_t *caption = caption_ = lv_label_create(card_);
    lv_label_set_text(caption, title);
    lv_obj_set_style_text_font(caption, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(t.text_secondary), 0);
    lv_obj_set_style_text_letter_space(caption, 1, 0);
    lv_obj_set_pos(caption, 8, 5);

    value_ = lv_label_create(card_);
    lv_label_set_text(value_, "--");
    lv_obj_set_style_text_font(value_, value_font, 0);
    lv_obj_set_style_text_color(value_, lv_color_hex(t.muted), 0);
    lv_obj_set_width(value_, width - 12);
    lv_label_set_long_mode(value_, LV_LABEL_LONG_CLIP);
    // Value sits in the middle of the space between caption and bar.
    lv_obj_align(value_, LV_ALIGN_LEFT_MID, 8, with_bar ? 1 : 6);

    if (with_bar) {
        bar_ = lv_bar_create(card_);
        lv_obj_set_size(bar_, width - 16, 4);
        lv_obj_align(bar_, LV_ALIGN_BOTTOM_MID, 0, -7);
        lv_bar_set_range(bar_, 0, BAR_STEPS);
        lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(bar_, lv_color_hex(t.surface_alt), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(bar_, 2, LV_PART_MAIN);
        lv_obj_set_style_radius(bar_, 2, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(bar_, lv_color_hex(t.muted), LV_PART_INDICATOR);
        lv_obj_add_flag(bar_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    }

    lv_obj_add_flag(caption, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(value_, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

void GaugeTile::set_value(const char *text, uint32_t color)
{
    if (!value_ || !text) return;
    const char *current = lv_label_get_text(value_);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(value_, text);
    if (color != value_color_) {
        lv_obj_set_style_text_color(value_, lv_color_hex(color), 0);
        value_color_ = color;
    }
}

void GaugeTile::set_level(float ratio, uint32_t color)
{
    if (!bar_) return;
    int32_t level = 0;
    if (std::isfinite(ratio) && ratio >= 0.0f)
        level = static_cast<int32_t>(std::lround((ratio > 1.0f ? 1.0f : ratio) * BAR_STEPS));
    if (level != level_) {
        lv_bar_set_value(bar_, level, LV_ANIM_OFF);
        level_ = level;
    }
    if (color != bar_color_) {
        lv_obj_set_style_bg_color(bar_, lv_color_hex(color), LV_PART_INDICATOR);
        bar_color_ = color;
    }
}

void GaugeTile::set_unavailable(const char *text, uint32_t muted)
{
    set_value(text, muted);
    set_level(-1.0f, muted);
}

void GaugeTile::set_caption(const char *text)
{
    if (!caption_ || !text) return;
    const char *current = lv_label_get_text(caption_);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(caption_, text);
}

void GaugeTile::make_balance()
{
    if (!bar_) return;
    lv_bar_set_mode(bar_, LV_BAR_MODE_SYMMETRICAL);
    lv_bar_set_range(bar_, -BAR_STEPS, BAR_STEPS);
    lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
    level_ = 0;
    // Centre tick so "no correction" is visible at a glance.
    lv_obj_t *tick = lv_obj_create(card_);
    lv_obj_set_size(tick, 2, 10);
    lv_obj_set_style_border_width(tick, 0, 0);
    lv_obj_set_style_radius(tick, 0, 0);
    lv_obj_set_style_pad_all(tick, 0, 0);
    lv_obj_set_style_bg_color(tick, lv_obj_get_style_text_color(caption_, LV_PART_MAIN), 0);
    lv_obj_align_to(tick, bar_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(tick, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

void GaugeTile::set_balance(float value, uint32_t color)
{
    if (!bar_) return;
    int32_t level = 0;
    if (std::isfinite(value))
        level = static_cast<int32_t>(std::lround((value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value) * BAR_STEPS));
    if (level != level_) {
        lv_bar_set_value(bar_, level, LV_ANIM_OFF);
        level_ = level;
    }
    if (color != bar_color_) {
        lv_obj_set_style_bg_color(bar_, lv_color_hex(color), LV_PART_INDICATOR);
        bar_color_ = color;
    }
}
