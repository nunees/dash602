#pragma once

#include <cstdint>

#include "lvgl.h"
#include "theme.hpp"

// Reminder strip over the header of every page (lv_layer_top()), e.g.
// "OLEO DO MOTOR: faltam 450 km" or "BATERIA FRACA: partida 9,4 V".
// Amber for a heads-up, red when urgent; a tap dismisses it. Created before AlarmBanner, so an engine alarm always
// draws on top of it. LVGL lock required for all calls.
class NoticeBanner
{
public:
    using DismissCallback = void (*)(void *context);

    void create(const Theme &theme, DismissCallback on_dismiss, void *context);
    // text == nullptr hides the strip. `extra` = further items not named.
    void show(const char *text, unsigned extra, bool urgent, const Theme &theme);

private:
    lv_obj_t *root_ = nullptr;
    lv_obj_t *label_ = nullptr;
    DismissCallback on_dismiss_ = nullptr;
    void *context_ = nullptr;
    bool visible_ = false;
    char last_[72] { };

    static void on_clicked(lv_event_t *event);
};
