#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "backlight.hpp"

// Owns the backlight level. MANUAL applies a fixed percentage; AUTO follows
// the CYD's ambient-light sensor (LDR on GPIO34, ADC1) from a small task:
// averaged + smoothed reading -> 0..1 light level -> AUTO_MIN..100 %,
// with a dead band and a gentle ramp so the screen never flickers.
// Thread-safe: setters may be called from any task (LVGL included).
class BrightnessController final
{
public:
    static constexpr uint8_t AUTO_MIN_PERCENT = 15; // night floor: still readable

    // Starts the sensor task. If the ADC fails, AUTO falls back to manual.
    esp_err_t init(Backlight &backlight, int ldr_gpio);

    void set_manual(uint8_t percent);
    void set_auto();
    void apply(bool auto_mode, uint8_t manual_percent) { auto_mode ? set_auto() : set_manual(manual_percent); }

    bool auto_mode() const { return auto_.load(); }
    bool sensor_available() const { return sensor_ok_; }
    // Backlight percentage currently driven (live value while in AUTO).
    uint8_t current_percent() const { return current_.load(); }
    // Smoothed ambient light, 0 = dark .. 100 = bright; 255 = no sensor yet.
    uint8_t ambient_percent() const { return ambient_.load(); }

private:
    static void task_entry(void *arg);
    void run();
    bool read_raw(int &raw);
    uint8_t target_for(float light) const;
    void drive(uint8_t percent);

    Backlight *backlight_ = nullptr;
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_channel_t channel_ { };
    bool sensor_ok_ = false;
    TaskHandle_t task_ = nullptr;

    std::mutex lock_; // serializes backlight writes between task and setters
    std::atomic<bool> auto_ { false };
    std::atomic<uint8_t> manual_ { 80 };
    std::atomic<uint8_t> current_ { 100 };
    std::atomic<uint8_t> ambient_ { 255 };
    std::atomic<bool> snap_ { false }; // next AUTO step jumps instead of ramping
    std::atomic<bool> has_reading_ { false };

    float smoothed_raw_ = -1.0f;
    uint8_t held_target_ = 100;
};
