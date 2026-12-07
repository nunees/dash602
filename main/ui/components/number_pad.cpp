#include "number_pad.hpp"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ui_factory.hpp"

namespace {
// 4 units per row. Integer layout: last row is "0" and OK, two units each.
const char *const INTEGER_MAP[] = {
    "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
    "4", "5", "6", "C", "\n",
    "7", "8", "9", LV_SYMBOL_CLOSE, "\n",
    "0", LV_SYMBOL_OK, "",
};
// Decimal layout: last row is ",", "0" and a two-unit OK.
const char *const DECIMAL_MAP[] = {
    "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
    "4", "5", "6", "C", "\n",
    "7", "8", "9", LV_SYMBOL_CLOSE, "\n",
    ",", "0", LV_SYMBOL_OK, "",
};

// "123456,7" -> "123.456,7"
void group(char *out, std::size_t size, const char *entry)
{
    const char *comma = std::strchr(entry, ',');
    const std::size_t int_len = comma ? static_cast<std::size_t>(comma - entry) : std::strlen(entry);
    std::size_t o = 0;
    for (std::size_t i = 0; i < int_len && o + 1 < size; ++i)
    {
        if (i > 0 && (int_len - i) % 3 == 0 && o + 2 < size)
            out[o++] = '.';
        out[o++] = entry[i];
    }
    for (const char *p = comma; p && *p && o + 1 < size; ++p)
        out[o++] = *p;
    out[o] = '\0';
}
} // namespace

void NumberPad::open(lv_obj_t *screen, const Theme &t, const Spec &spec, double initial,
                     SubmitCallback on_submit, void *context)
{
    if (!screen || root_)
        return;
    spec_ = spec;
    spec_.integer_digits = std::clamp<uint8_t>(spec_.integer_digits, 1, 7);
    spec_.decimals = std::min<uint8_t>(spec_.decimals, 3);
    on_submit_ = on_submit;
    context_ = context;
    text_color_ = t.primary;
    muted_color_ = t.muted;
    error_color_ = t.error;

    // Initial value, trimmed to what the keypad itself could type.
    entry_[0] = '\0';
    if (std::isfinite(initial) && initial > 0.0)
    {
        char wide[24];
        std::snprintf(wide, sizeof(wide), "%.*f", static_cast<int>(spec_.decimals), std::min(initial, 9999999.0));
        std::size_t n = 0;
        for (std::size_t i = 0; wide[i] != '\0' && n < MAX_CHARS; ++i)
            entry_[n++] = wide[i] == '.' ? ',' : wide[i];
        entry_[n] = '\0';
        // Drop trailing decimal zeros ("35,40" -> "35,4", "12,00" -> "12").
        if (std::strchr(entry_, ','))
        {
            while (n > 0 && entry_[n - 1] == '0') entry_[--n] = '\0';
            if (n > 0 && entry_[n - 1] == ',') entry_[--n] = '\0';
        }
    }

    root_ = lv_obj_create(screen);
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 320, 240);
    lv_obj_set_style_bg_color(root_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);

    // Top-left stays free for the HeaderStatus icons.
    lv_obj_t *title = UiFactory::create_label(root_, spec_.title, &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -10, 8);

    value_label_ = UiFactory::create_label(root_, "", &lv_font_montserrat_18, t.primary);
    lv_obj_set_pos(value_label_, 12, 30);
    lv_obj_set_width(value_label_, 170);
    hint_label_ = UiFactory::create_label(root_, spec_.hint, &lv_font_montserrat_12, t.muted);
    lv_obj_set_width(hint_label_, 130);
    lv_obj_set_style_text_align(hint_label_, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(hint_label_, 178, 34);

    lv_obj_t *keys = lv_buttonmatrix_create(root_);
    if (spec_.decimals > 0)
    {
        lv_buttonmatrix_set_map(keys, DECIMAL_MAP);
        lv_buttonmatrix_set_button_width(keys, 14, 2); // OK
    }
    else
    {
        lv_buttonmatrix_set_map(keys, INTEGER_MAP);
        lv_buttonmatrix_set_button_width(keys, 12, 2); // 0
        lv_buttonmatrix_set_button_width(keys, 13, 2); // OK
    }
    lv_obj_set_pos(keys, 6, 60);
    lv_obj_set_size(keys, 308, 176);
    lv_obj_set_style_bg_opa(keys, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(keys, 0, 0);
    lv_obj_set_style_pad_all(keys, 2, 0);
    lv_obj_set_style_pad_gap(keys, 4, 0);
    lv_obj_set_style_bg_color(keys, lv_color_hex(t.surface_alt), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, lv_color_hex(t.accent_secondary), static_cast<lv_style_selector_t>(LV_PART_ITEMS) | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(keys, lv_color_hex(t.primary), LV_PART_ITEMS);
    lv_obj_set_style_text_font(keys, &lv_font_montserrat_18, LV_PART_ITEMS);
    lv_obj_set_style_radius(keys, 6, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_border_width(keys, 0, LV_PART_ITEMS);
    lv_obj_add_event_cb(keys, on_key, LV_EVENT_VALUE_CHANGED, this);

    render();
}

void NumberPad::close()
{
    if (root_)
        lv_obj_delete(root_);
    forget();
}

void NumberPad::forget()
{
    root_ = value_label_ = hint_label_ = nullptr;
    on_submit_ = nullptr;
    context_ = nullptr;
}

void NumberPad::render()
{
    if (!value_label_)
        return;
    char grouped[24];
    char text[40];
    if (entry_[0])
    {
        group(grouped, sizeof(grouped), entry_);
        std::snprintf(text, sizeof(text), "%s %s", grouped, spec_.unit);
    }
    else
        std::snprintf(text, sizeof(text), "_ %s", spec_.unit);
    lv_label_set_text(value_label_, text);
    lv_obj_set_style_text_color(hint_label_, lv_color_hex(muted_color_), 0);
}

void NumberPad::press(const char *key)
{
    std::size_t len = std::strlen(entry_);
    const char *comma = std::strchr(entry_, ',');

    if (std::strcmp(key, LV_SYMBOL_BACKSPACE) == 0)
    {
        if (len > 0) entry_[len - 1] = '\0';
    }
    else if (std::strcmp(key, "C") == 0)
        entry_[0] = '\0';
    else if (std::strcmp(key, ",") == 0)
    {
        if (spec_.decimals > 0 && !comma && len + 2 <= MAX_CHARS)
        {
            if (len == 0) entry_[len++] = '0';
            entry_[len++] = ',';
            entry_[len] = '\0';
        }
    }
    else if (key[0] >= '0' && key[0] <= '9' && key[1] == '\0')
    {
        if (comma)
        {
            const auto decimals = static_cast<std::size_t>(entry_ + len - comma - 1);
            if (decimals >= spec_.decimals || len >= MAX_CHARS)
                return;
        }
        else
        {
            if (len == 1 && entry_[0] == '0')
                len = 0; // no leading zeros
            if (len >= spec_.integer_digits)
                return;
        }
        entry_[len] = key[0];
        entry_[len + 1] = '\0';
    }
    render();
}

void NumberPad::submit()
{
    char plain[MAX_CHARS + 1];
    std::size_t n = 0;
    for (; entry_[n] != '\0' && n < MAX_CHARS; ++n)
        plain[n] = entry_[n] == ',' ? '.' : entry_[n];
    plain[n] = '\0';
    const double value = n > 0 ? std::strtod(plain, nullptr) : 0.0;

    if (on_submit_ && !on_submit_(value, context_))
    {
        if (hint_label_)
            lv_obj_set_style_text_color(hint_label_, lv_color_hex(error_color_), 0);
        return;
    }
    close();
}

void NumberPad::on_key(lv_event_t *event)
{
    auto *self = static_cast<NumberPad *>(lv_event_get_user_data(event));
    auto *keys = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!self || !self->root_ || !keys)
        return;
    const uint32_t id = lv_buttonmatrix_get_selected_button(keys);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE)
        return;
    const char *key = lv_buttonmatrix_get_button_text(keys, id);
    if (!key)
        return;
    if (std::strcmp(key, LV_SYMBOL_OK) == 0)
        self->submit();
    else if (std::strcmp(key, LV_SYMBOL_CLOSE) == 0)
        self->close();
    else
        self->press(key);
}
