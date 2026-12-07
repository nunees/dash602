#include "alarm_banner.hpp"

#include <cstdio>
#include <cstring>

namespace {
constexpr lv_coord_t HEIGHT = 28; // covers the header row
constexpr uint32_t PULSE_MS = 600;

void pulse_exec(void *obj, int32_t value)
{
    lv_obj_set_style_bg_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(value), 0);
}
} // namespace

void AlarmBanner::create(const Theme &theme, AckCallback on_ack, void *context)
{
    if (root_)
        return;
    on_ack_ = on_ack;
    context_ = context;

    root_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 320, HEIGHT);
    lv_obj_set_style_bg_color(root_, lv_color_hex(theme.error), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root_, on_clicked, LV_EVENT_CLICKED, this);

    label_ = lv_label_create(root_);
    lv_obj_set_width(label_, 304);
    lv_label_set_long_mode(label_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(label_, lv_color_hex(theme.bg), 0);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label_, LV_ALIGN_CENTER, 0, 0);

    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void AlarmBanner::show(const char *text, unsigned extra, const Theme &theme)
{
    if (!root_)
        return;
    if (!text)
    {
        if (visible_)
        {
            lv_anim_delete(root_, pulse_exec);
            lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
            visible_ = false;
            last_[0] = '\0';
        }
        return;
    }

    char line[64];
    if (extra > 0)
        std::snprintf(line, sizeof(line), LV_SYMBOL_WARNING " %s  +%u", text, extra);
    else
        std::snprintf(line, sizeof(line), LV_SYMBOL_WARNING " %s", text);
    if (std::strcmp(line, last_) != 0)
    {
        std::strncpy(last_, line, sizeof(last_) - 1);
        lv_label_set_text(label_, line);
    }
    lv_obj_set_style_bg_color(root_, lv_color_hex(theme.error), 0);

    if (!visible_)
    {
        visible_ = true;
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_to_index(root_, -1); // above the header icons
        // Slow pulse so it reads as an alarm, not a title bar.
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, root_);
        lv_anim_set_exec_cb(&a, pulse_exec);
        lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_60);
        lv_anim_set_duration(&a, PULSE_MS);
        lv_anim_set_reverse_duration(&a, PULSE_MS);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    }
}

void AlarmBanner::on_clicked(lv_event_t *event)
{
    auto *self = static_cast<AlarmBanner *>(lv_event_get_user_data(event));
    if (!self)
        return;
    if (self->on_ack_)
        self->on_ack_(self->context_);
    self->show(nullptr, 0, Theme { }); // hide now; next refresh agrees
}
