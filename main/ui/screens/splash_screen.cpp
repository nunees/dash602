#include "splash_screen.hpp"

#include <cstdio>
#include <cstring>
#include "esp_log.h"
#include "debug_log.hpp"

namespace {
constexpr lv_coord_t BAR_WIDTH = 200;
constexpr lv_coord_t BAR_Y = 40; // offset from screen centre

lv_obj_t *plain_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}
} // namespace

void SplashScreen::create()
{
    if (screen_)
        return;

    const Theme &theme = theme_.get_theme();
    DBG_LOGI(TAG, "Rendering splash screen");

    screen_ = lv_obj_create(nullptr);
    lv_obj_set_size(screen_, 320, 240);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(theme.bg), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen_, 0, 0);
    lv_obj_set_style_pad_all(screen_, 0, 0);
    lv_obj_remove_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);

    // Wordmark "CORSAI" + "R", same two-tone treatment as the screen headers,
    // kept centred as one unit by a transparent flex row.
    lv_obj_t *mark = lv_obj_create(screen_);
    lv_obj_remove_style_all(mark);
    lv_obj_set_size(mark, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(mark, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(mark, 1, 0);
    lv_obj_align(mark, LV_ALIGN_CENTER, 0, -30);
    plain_label(mark, "CORSAI", &lv_font_montserrat_42, theme.accent);
    plain_label(mark, "R", &lv_font_montserrat_42, theme.logo);

    lv_obj_t *subtitle = plain_label(screen_, "VISION", &lv_font_montserrat_12, theme.text_secondary);
    lv_obj_set_style_text_letter_space(subtitle, 8, 0);
    lv_obj_align(subtitle, LV_ALIGN_CENTER, 4, 4); // +4: letter-space adds trailing gap

    // Slim progress track.
    progress_bar_ = lv_bar_create(screen_);
    lv_obj_set_size(progress_bar_, BAR_WIDTH, 4);
    lv_obj_align(progress_bar_, LV_ALIGN_CENTER, 0, BAR_Y);
    lv_bar_set_range(progress_bar_, 0, 100);
    lv_bar_set_value(progress_bar_, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(progress_bar_, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(progress_bar_, 2, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(progress_bar_, lv_color_hex(theme.surface_alt), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(progress_bar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress_bar_, lv_color_hex(theme.accent), LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(progress_bar_, 180, LV_PART_MAIN); // short, snappy fill

    status_label_ = plain_label(screen_, "Iniciando...", &lv_font_montserrat_12, theme.text_secondary);
    lv_obj_set_width(status_label_, BAR_WIDTH - 40);
    lv_label_set_long_mode(status_label_, LV_LABEL_LONG_DOT);
    lv_obj_align_to(status_label_, progress_bar_, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 8);

    percent_label_ = plain_label(screen_, "0%", &lv_font_montserrat_12, theme.muted);
    lv_obj_set_width(percent_label_, 40);
    lv_obj_set_style_text_align(percent_label_, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align_to(percent_label_, progress_bar_, LV_ALIGN_OUT_BOTTOM_RIGHT, 0, 8);

    lv_obj_t *footer = plain_label(screen_, "ESP-NOW  -  KW81", &lv_font_montserrat_10, theme.muted);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -8);

    progress_ = 0;
}

void SplashScreen::show()
{
    if (screen_)
        lv_screen_load(screen_);
}

void SplashScreen::set_status(const char *status)
{
    if (!status_label_ || !status)
        return;
    const char *current = lv_label_get_text(status_label_);
    if (current && std::strcmp(current, status) == 0)
        return;
    lv_label_set_text(status_label_, status);
}

void SplashScreen::set_progress(int progress)
{
    if (!progress_bar_)
        return;
    progress = progress < 0 ? 0 : (progress > 100 ? 100 : progress);
    if (progress == progress_)
        return;
    progress_ = progress;
    lv_bar_set_value(progress_bar_, progress, LV_ANIM_ON);

    char text[8];
    std::snprintf(text, sizeof(text), "%d%%", progress);
    lv_label_set_text(percent_label_, text);
    lv_obj_set_style_text_color(percent_label_,
        lv_color_hex(progress >= 100 ? theme_.get_theme().success : theme_.get_theme().muted), 0);
}

void SplashScreen::finish(lv_obj_t *next_screen)
{
    if (!screen_)
        return;

    if (next_screen)
    {
        lv_screen_load_anim(next_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, true);
        forget(); // LVGL deletes the splash when the fade ends
        return;
    }

    if (lv_screen_active() != screen_)
    {
        lv_obj_delete(screen_);
        forget();
    }
    else
    {
        ESP_LOGW(TAG, "finish(nullptr) while splash is active; keeping it");
    }
}

void SplashScreen::forget()
{
    screen_ = nullptr;
    status_label_ = nullptr;
    percent_label_ = nullptr;
    progress_bar_ = nullptr;
    progress_ = -1;
}

lv_obj_t *SplashScreen::get_screen() const { return screen_; }
