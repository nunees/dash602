#include "brightness_controller.hpp"

#include <algorithm>
#include <cmath>

#include "esp_log.h"
#include "sdkconfig.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "BRIGHTNESS";

namespace {
// Raw ADC readings (0 dB attenuation, 12 bit) at the ends of the light range.
// On the CYD the reading FALLS as light increases. Tune in menuconfig ->
// Corsair Vision, using the raw values printed in debug mode.
#ifdef CONFIG_CORSAIR_LDR_DARK_RAW
constexpr int DARK_RAW = CONFIG_CORSAIR_LDR_DARK_RAW;
#else
constexpr int DARK_RAW = 800;
#endif
#ifdef CONFIG_CORSAIR_LDR_BRIGHT_RAW
constexpr int BRIGHT_RAW = CONFIG_CORSAIR_LDR_BRIGHT_RAW;
#else
constexpr int BRIGHT_RAW = 20;
#endif

constexpr uint32_t PERIOD_MS = 100;
constexpr int SAMPLES = 8;             // averaged per period
constexpr float SMOOTHING = 0.08f;     // EMA per period: ~1.2 s time constant
constexpr uint8_t DEAD_BAND = 4;       // % change needed before retargeting
constexpr uint8_t RAMP_STEP = 2;       // % per period: full sweep in ~4 s
constexpr uint32_t LOG_EVERY = 20;     // debug log every 2 s
} // namespace

esp_err_t BrightnessController::init(Backlight &backlight, int ldr_gpio)
{
    backlight_ = &backlight;
    current_.store(backlight.percent());

    adc_unit_t unit { };
    esp_err_t err = adc_oneshot_io_to_channel(ldr_gpio, &unit, &channel_);
    if (err == ESP_OK)
    {
        adc_oneshot_unit_init_cfg_t unit_cfg { };
        unit_cfg.unit_id = unit;
        unit_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
        err = adc_oneshot_new_unit(&unit_cfg, &adc_);
    }
    if (err == ESP_OK)
    {
        // 0 dB: ~0..1 V full scale. The CYD divider gives a small signal,
        // so this keeps most of the 12-bit resolution.
        adc_oneshot_chan_cfg_t chan_cfg { };
        chan_cfg.atten = ADC_ATTEN_DB_0;
        chan_cfg.bitwidth = ADC_BITWIDTH_12;
        err = adc_oneshot_config_channel(adc_, channel_, &chan_cfg);
    }
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "Light sensor unavailable on GPIO%d (%s); auto brightness disabled",
                 ldr_gpio, esp_err_to_name(err));
        return err;
    }
    sensor_ok_ = true;

    if (xTaskCreate(&BrightnessController::task_entry, "brightness", 3072, this, 2, &task_) != pdPASS)
    {
        task_ = nullptr;
        sensor_ok_ = false;
        ESP_LOGW(TAG, "Brightness task not created; auto brightness disabled");
        return ESP_FAIL;
    }
    return ESP_OK;
}

void BrightnessController::set_manual(uint8_t percent)
{
    std::lock_guard<std::mutex> guard(lock_);
    auto_.store(false);
    manual_.store(percent);
    drive(percent);
}

void BrightnessController::set_auto()
{
    std::lock_guard<std::mutex> guard(lock_);
    if (!sensor_ok_)
    {
        // No sensor: AUTO behaves like the last manual level.
        auto_.store(false);
        drive(manual_.load());
        return;
    }
    // At boot (no reading yet) jump straight to the light level; later
    // switches ramp from wherever the backlight is.
    if (!auto_.exchange(true) && !has_reading_.load())
        snap_.store(true);
}

// lock_ held.
void BrightnessController::drive(uint8_t percent)
{
    if (backlight_ && backlight_->set_percent(percent) == ESP_OK)
        current_.store(percent);
}

bool BrightnessController::read_raw(int &raw)
{
    int sum = 0;
    for (int i = 0; i < SAMPLES; ++i)
    {
        int value = 0;
        if (adc_oneshot_read(adc_, channel_, &value) != ESP_OK)
            return false;
        sum += value;
    }
    raw = sum / SAMPLES;
    return true;
}

uint8_t BrightnessController::target_for(float light) const
{
    const float pct = AUTO_MIN_PERCENT + (100.0f - AUTO_MIN_PERCENT) * light;
    return static_cast<uint8_t>(std::clamp(std::lround(pct), static_cast<long>(AUTO_MIN_PERCENT), 100L));
}

void BrightnessController::task_entry(void *arg)
{
    static_cast<BrightnessController *>(arg)->run();
    vTaskDelete(nullptr);
}

void BrightnessController::run()
{
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t tick = 0;

    while (true)
    {
        int raw = 0;
        if (read_raw(raw))
        {
            const bool first = smoothed_raw_ < 0.0f;
            smoothed_raw_ = first ? static_cast<float>(raw)
                                  : smoothed_raw_ + SMOOTHING * (static_cast<float>(raw) - smoothed_raw_);

            // Works whichever way the divider is wired (DARK_RAW > or < BRIGHT_RAW).
            const float light = std::clamp((DARK_RAW - smoothed_raw_) / static_cast<float>(DARK_RAW - BRIGHT_RAW), 0.0f, 1.0f);
            ambient_.store(static_cast<uint8_t>(std::lround(light * 100.0f)));
            has_reading_.store(true);

            const uint8_t target = target_for(light);
            if (first || std::abs(static_cast<int>(target) - static_cast<int>(held_target_)) >= DEAD_BAND)
                held_target_ = target;
            // Always settle fully at the extremes despite the dead band.
            if (target == AUTO_MIN_PERCENT || target == 100)
                held_target_ = target;

            {
                std::lock_guard<std::mutex> guard(lock_);
                if (auto_.load())
                {
                    const int now = current_.load();
                    int next = held_target_;
                    if (!snap_.exchange(false))
                        next = now + std::clamp(static_cast<int>(held_target_) - now,
                                                -static_cast<int>(RAMP_STEP), static_cast<int>(RAMP_STEP));
                    if (next != now)
                        drive(static_cast<uint8_t>(next));
                }
            }

            if (++tick % LOG_EVERY == 0)
                DBG_LOGI(TAG, "LDR raw=%d smooth=%.0f light=%u%% target=%u%% backlight=%u%% (%s)",
                         raw, static_cast<double>(smoothed_raw_), static_cast<unsigned>(ambient_.load()),
                         static_cast<unsigned>(held_target_), static_cast<unsigned>(current_.load()),
                         auto_.load() ? "auto" : "manual");
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(PERIOD_MS));
    }
}
