#include "hardware_service.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_lvgl_port.h"
#include "sdcard.hpp"
#include "config_manager.hpp"
#include "debug_log.hpp"
#include "i2c_probe.hpp"

static constexpr const char *TAG = "HARDWARE";
HardwareService::HardwareService() : lvgl_(display_) {}
esp_err_t HardwareService::touch_start(void *ctx) { return static_cast<LVGLDisplay*>(ctx)->start_touch(); }
esp_err_t HardwareService::touch_stop(void *ctx) { return static_cast<LVGLDisplay*>(ctx)->stop_touch(); }
esp_err_t HardwareService::sd_start(void *ctx) { return static_cast<SDCard*>(ctx)->init() ? ESP_OK : ESP_FAIL; }
esp_err_t HardwareService::sd_stop(void *ctx) { return static_cast<SDCard*>(ctx)->deinit() ? ESP_OK : ESP_FAIL; }

esp_err_t HardwareService::release_sd() {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= 3; ++attempt) {
        err = shared_spi_.enter_touch_mode();
        if (err == ESP_OK) return ESP_OK;
        ESP_LOGW(TAG, "Touch restore attempt %d failed: %s", attempt, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    ESP_LOGE(TAG, "Touchscreen could not be restored after SD access");
    return err;
}

esp_err_t HardwareService::init() {
    esp_err_t err = display_.init();
    if (err != ESP_OK) return err;
    // Not fatal: without PWM the backlight simply stays fully on.
    if (backlight_.init(Display::backlight_pin()) != ESP_OK)
        ESP_LOGW(TAG, "Backlight PWM unavailable; brightness fixed at 100%%");
    // CYD ambient-light sensor (LDR). Not fatal: AUTO falls back to manual.
    brightness_.init(backlight_, Display::LDR_PIN);
    err = lvgl_.init();
    if (err != ESP_OK) return err;

    SPIShareManager::Client touch{};
    touch.start = touch_start;
    touch.stop = touch_stop;
    touch.context = &lvgl_;
    SPIShareManager::Client sd{};
    sd.start = sd_start;
    sd.stop = sd_stop;
    sd.context = &SDCard::getInstance();

    err = shared_spi_.init(touch, sd);
    if (err != ESP_OK) return err;

    err = shared_spi_.enter_sd_mode();
    if (err == ESP_OK) {
        ConfigManager::getInstance().load();
    } else {
        ESP_LOGW(TAG, "SD unavailable, using defaults");
        ConfigManager::getInstance().setDefaults();
    }
    // The SD/Touch SPI bus is shared; always restore Touch mode.
    err = shared_spi_.enter_touch_mode();
    if (err != ESP_OK) return err;

    lv_indev_t *touch_indev = lvgl_.get_touch_indev();
    if (!touch_indev) return ESP_ERR_INVALID_STATE;
    if (!lvgl_port_lock(1000)) return ESP_ERR_TIMEOUT;
    lv_indev_enable(touch_indev, true);
    lv_indev_set_gesture_min_distance(touch_indev, 20);
    lv_indev_set_gesture_min_velocity(touch_indev, 2);
    lvgl_port_unlock();
    DBG_LOGI(TAG, "Display, SD and touch ready");
    // Diagnostic: report any add-on I2C device (EEPROM) on CN1. Not fatal.
    I2cProbe::scan();
    return ESP_OK;
}
