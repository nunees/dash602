#include "backlight.hpp"

#include "driver/ledc.h"
#include "esp_log.h"

static constexpr const char *TAG = "BACKLIGHT";

namespace {
constexpr ledc_mode_t MODE = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t TIMER = LEDC_TIMER_0;
constexpr ledc_channel_t CHANNEL = LEDC_CHANNEL_0;
constexpr ledc_timer_bit_t RESOLUTION = LEDC_TIMER_10_BIT;
constexpr uint32_t MAX_DUTY = (1U << 10) - 1U;
constexpr uint32_t FREQ_HZ = 5000; // above visible flicker, below panel driver whine
} // namespace

esp_err_t Backlight::init(int gpio)
{
    if (initialized_)
        return ESP_OK;

    ledc_timer_config_t timer { };
    timer.speed_mode = MODE;
    timer.duty_resolution = RESOLUTION;
    timer.timer_num = TIMER;
    timer.freq_hz = FREQ_HZ;
    timer.clk_cfg = LEDC_AUTO_CLK;
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Timer config failed: %s", esp_err_to_name(err));
        return err;
    }

    ledc_channel_config_t channel { };
    channel.gpio_num = gpio;
    channel.speed_mode = MODE;
    channel.channel = CHANNEL;
    channel.timer_sel = TIMER;
    channel.duty = MAX_DUTY; // stay fully on until settings are applied
    channel.hpoint = 0;
    err = ledc_channel_config(&channel);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Channel config failed: %s", esp_err_to_name(err));
        return err;
    }

    initialized_ = true;
    percent_ = 100;
    return ESP_OK;
}

esp_err_t Backlight::set_percent(uint8_t percent)
{
    if (percent > 100) percent = 100;
    if (!initialized_) return ESP_ERR_INVALID_STATE;
    if (percent == percent_) return ESP_OK;

    // Square curve: perceived brightness is far from linear in duty, so the
    // lower half of the slider would otherwise look almost the same.
    const uint32_t duty = (MAX_DUTY * percent * percent) / 10000U;
    esp_err_t err = ledc_set_duty(MODE, CHANNEL, duty);
    if (err == ESP_OK) err = ledc_update_duty(MODE, CHANNEL);
    if (err == ESP_OK) percent_ = percent;
    return err;
}
