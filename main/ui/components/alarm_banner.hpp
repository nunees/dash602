#pragma once

#include <cstdint>

#include "lvgl.h"
#include "theme.hpp"

// Full-width alarm strip over the header of every page (lv_layer_top()).
// Shown while there is an unacknowledged alarm; a tap acknowledges it.
// Acknowledged alarms that are still active stay visible as the red
// check-engine icon in HeaderStatus. LVGL lock required for all calls.
class AlarmBanner
{
public:
    using AckCallback = void (*)(void *context);

    void create(const Theme &theme, AckCallback on_ack, void *context);
    // text == nullptr hides the banner. `extra` = further alarms not named.
    void show(const char *text, unsigned extra, const Theme &theme);

private:
    lv_obj_t *root_ = nullptr;
    lv_obj_t *label_ = nullptr;
    AckCallback on_ack_ = nullptr;
    void *context_ = nullptr;
    bool visible_ = false;
    char last_[64] { };

    static void on_clicked(lv_event_t *event);
};
