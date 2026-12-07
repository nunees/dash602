#pragma once

#include <cstdint>
#include "esp_err.h"

// PWM backlight on the CYD's LCD_BL pin (GPIO21, active high) via LEDC.
// Takes the pin over from the plain GPIO set up in Display::init().
class Backlight final
{
public:
    esp_err_t init(int gpio);
    // 0..100 %, perceptually corrected. Before init() it is a no-op.
    esp_err_t set_percent(uint8_t percent);
    uint8_t percent() const { return percent_; }

private:
    bool initialized_ = false;
    uint8_t percent_ = 100;
};
