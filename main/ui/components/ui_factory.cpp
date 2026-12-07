
#include "ui_factory.hpp"
#include "theme.hpp"

lv_obj_t *UiFactory::create_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_coord_t height, uint32_t background_color, uint32_t border_color)
{
    lv_obj_t *card = lv_obj_create(parent);

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, width, height);

    lv_obj_set_style_bg_color(card, lv_color_hex(background_color), 0);

    lv_obj_set_style_border_color(card, lv_color_hex(border_color), 0);

    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 5, 0);

    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);

    return card;
}

lv_obj_t *UiFactory::create_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);

    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);

    lv_obj_remove_flag(label, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_GESTURE_BUBBLE);

    return label;
}

lv_obj_t *UiFactory::create_separator(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, uint32_t color)
{
    lv_obj_t *separator = lv_obj_create(parent);

    lv_obj_set_pos(separator, x, y);
    lv_obj_set_size(separator, width, 1);

    lv_obj_set_style_bg_color(separator, lv_color_hex(color), 0);

    lv_obj_set_style_border_width(separator, 0, 0);
    lv_obj_set_style_radius(separator, 0, 0);
    lv_obj_set_style_pad_all(separator, 0, 0);

    lv_obj_remove_flag(separator, LV_OBJ_FLAG_SCROLLABLE);

    return separator;
}

lv_obj_t *UiFactory::create_screen(lv_coord_t width, lv_coord_t height, const Theme &theme)
{
    lv_obj_t *screen = lv_obj_create(nullptr);

    if (!screen)
        return nullptr;

    lv_obj_set_size(screen, width, height);

    lv_obj_set_style_bg_color(screen, lv_color_hex(theme.bg), 0);

    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_radius(screen, 0, 0);

    // lv_obj_remove_flag(
    //     screen,
    //     LV_OBJ_FLAG_SCROLLABLE
    // );

    return screen;
}