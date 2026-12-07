#pragma once
#include "esp_err.h"
#include "backlight.hpp"
#include "brightness_controller.hpp"
#include "display.hpp"
#include "lvgl_manager.hpp"
#include "spi_share_manager.hpp"

// Owns display and shared SPI startup. It does not own an application task.
class HardwareService final {
public:
    HardwareService();
    esp_err_t init();
    LVGLDisplay &lvgl() { return lvgl_; }
    // Safe from any task. auto_mode follows the light sensor (falls back to
    // manual_percent when the sensor is unavailable).
    void set_brightness(bool auto_mode, uint8_t manual_percent) { brightness_.apply(auto_mode, manual_percent); }
    BrightnessController &brightness() { return brightness_; }
    // SD card on the shared SPI3: acquire = SD mounted at /sdcard (touch off),
    // release = SD unmounted, touch back. Never call with the LVGL lock held.
    esp_err_t acquire_sd() { return shared_spi_.enter_sd_mode(); }
    // Retries: touch must come back or the user is locked out of the UI.
    esp_err_t release_sd();
private:
    static esp_err_t touch_start(void *ctx);
    static esp_err_t touch_stop(void *ctx);
    static esp_err_t sd_start(void *ctx);
    static esp_err_t sd_stop(void *ctx);
    Display display_;
    Backlight backlight_;
    BrightnessController brightness_;
    LVGLDisplay lvgl_;
    SPIShareManager shared_spi_;
};
