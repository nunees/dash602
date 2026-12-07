
#include "metric_card.hpp"

#include <cstring>
#include "ui_factory.hpp"

void MetricCard::create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_coord_t height, const char *title, const char *initial_value, uint32_t value_color,
    uint32_t background_color, uint32_t border_color, uint32_t title_color, const lv_font_t *title_font, const lv_font_t *value_font)
{
    card_ = UiFactory::create_card(parent, x, y, width, height, background_color, border_color);

    lv_obj_add_flag(card_, LV_OBJ_FLAG_GESTURE_BUBBLE);

    title_ = UiFactory::create_label(card_, title, title_font ? title_font : &lv_font_montserrat_14, title_color);
    lv_obj_set_pos(title_, 4, 1);

    value_ = UiFactory::create_label(card_, initial_value, value_font ? value_font : &lv_font_montserrat_18, value_color);
    lv_obj_set_pos(value_, 4, 17);
}

void MetricCard::set_value(const char *text)
{
    if (value_ == nullptr || text == nullptr)
        return;

    // Screens refresh every 250 ms; re-setting identical text still
    // invalidates the label and forces an SPI redraw.
    const char *current = lv_label_get_text(value_);
    if (current != nullptr && std::strcmp(current, text) == 0)
        return;

    lv_label_set_text(value_, text);

    if (icon_ != nullptr)
    {
        lv_obj_align_to(icon_, value_, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
    }
}

void MetricCard::set_color(uint32_t color)
{
    if (value_ != nullptr)
    {
        if (lv_color_to_u32(lv_obj_get_style_text_color(value_, LV_PART_MAIN)) == (0xFF000000u | color))
            return;
        lv_obj_set_style_text_color(value_, lv_color_hex(color), 0);
    }
}

void MetricCard::set_title(const char *text)
{
    if (title_ != nullptr)
        lv_label_set_text(title_, text);
}

void MetricCard::set_icon(const char *symbol, uint32_t color)
{
    if (card_ == nullptr || value_ == nullptr)
        return;

    if (icon_ == nullptr)
    {
        icon_ = UiFactory::create_label(card_, symbol, &lv_font_montserrat_14, color);
    }
    else
    {
        lv_label_set_text(icon_, symbol);
        lv_obj_set_style_text_color(icon_, lv_color_hex(color), 0);
    }

    lv_obj_align_to(icon_, value_, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
}

lv_obj_t *MetricCard::get_object() const { return card_; }

void MetricCard::center_content()
{
    if (!card_ || !title_ || !value_)
        return;

    // Center title horizontally
    lv_obj_align(title_, LV_ALIGN_TOP_MID, 0, 1);

    // Center value horizontally
    lv_obj_align(value_, LV_ALIGN_TOP_MID, 0, 17);

    // Keep optional icon beside the value
    if (icon_)
    {
        lv_obj_align_to(icon_, value_, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
    }
}
