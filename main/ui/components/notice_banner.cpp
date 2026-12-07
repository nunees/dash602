#include "notice_banner.hpp"

#include <cstdio>
#include <cstring>

namespace {
constexpr lv_coord_t HEIGHT = 28; // covers the header row, as AlarmBanner
}

void NoticeBanner::create(const Theme &theme, DismissCallback on_dismiss, void *context)
{
    if (root_)
        return;
    on_dismiss_ = on_dismiss;
    context_ = context;

    root_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 320, HEIGHT);
    lv_obj_set_style_bg_color(root_, lv_color_hex(theme.attention), 0);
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

void NoticeBanner::show(const char *text, unsigned extra, bool urgent, const Theme &theme)
{
    if (!root_)
        return;
    if (!text)
    {
        if (visible_)
        {
            lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
            visible_ = false;
            last_[0] = '\0';
        }
        return;
    }

    char line[sizeof(last_)];
    if (extra > 0)
        std::snprintf(line, sizeof(line), LV_SYMBOL_BELL " %s  +%u", text, extra);
    else
        std::snprintf(line, sizeof(line), LV_SYMBOL_BELL " %s", text);
    if (std::strcmp(line, last_) != 0)
    {
        std::snprintf(last_, sizeof(last_), "%s", line);
        lv_label_set_text(label_, line);
    }
    lv_obj_set_style_bg_color(root_, lv_color_hex(urgent ? theme.error : theme.attention), 0);

    if (!visible_)
    {
        visible_ = true;
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    }
}

void NoticeBanner::on_clicked(lv_event_t *event)
{
    auto *self = static_cast<NoticeBanner *>(lv_event_get_user_data(event));
    if (!self)
        return;
    if (self->on_dismiss_)
        self->on_dismiss_(self->context_);
    self->show(nullptr, 0, false, Theme { }); // hide now; next refresh agrees
}
