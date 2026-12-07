#pragma once

#include <cstdint>

#include "lvgl.h"
#include "theme.hpp"

// Full-screen numeric keypad drawn over a page: title, the value being
// typed ("35,42 L", pt-BR separators) and a 1-9 / 0 / OK key grid.
// Optional decimal comma. LVGL lock required for all calls.
//
// The panel is clickable without EVENT_BUBBLE, so touches on it never
// reach the page's swipe navigation.
class NumberPad
{
public:
    // Return false to reject the value (out of range): the pad stays open
    // and flags the hint. Return true and the pad closes itself.
    using SubmitCallback = bool (*)(double value, void *context);

    struct Spec
    {
        const char *title = "";
        const char *hint = "";        // e.g. the accepted range
        const char *unit = "";        // "km", "L"
        uint8_t integer_digits = 6;
        uint8_t decimals = 0;         // 0 = integers only
    };

    void open(lv_obj_t *screen, const Theme &theme, const Spec &spec, double initial,
              SubmitCallback on_submit, void *context);
    void close();
    // The page was deleted with the pad on it: drop the pointers only.
    void forget();
    bool is_open() const { return root_ != nullptr; }

private:
    static constexpr uint8_t MAX_CHARS = 12;

    lv_obj_t *root_ = nullptr;
    lv_obj_t *value_label_ = nullptr;
    lv_obj_t *hint_label_ = nullptr;
    Spec spec_ { };
    uint32_t text_color_ = 0;
    uint32_t muted_color_ = 0;
    uint32_t error_color_ = 0;
    SubmitCallback on_submit_ = nullptr;
    void *context_ = nullptr;
    char entry_[MAX_CHARS + 1] { };   // digits and at most one ','

    void render();
    void press(const char *key);
    void submit();
    static void on_key(lv_event_t *event);
};
