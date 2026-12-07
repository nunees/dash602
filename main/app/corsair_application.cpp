#include "corsair_application.hpp"
#include "esp_log.h"
#include "fuel_profile.hpp"
#include "settings_store.hpp"
#include "sdcard.hpp"
#include "esp_app_desc.h"
#include "esp_system.h"
#include <cmath>
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "CORSAIR_APP";

CorsairApplication::CorsairApplication()
    : splash_(theme_),
      telemetry_(link_.datalink(), dtc_),
      screens_(theme_),
      refresh_(telemetry_, screens_, analytics_),
      discovery_(link_.datalink(), VehicleLink::VEHICLE_MAC,
                 VehicleLink::DASHBOARD_DEVICE_ID,
                 VehicleLink::VEHICLE_DEVICE_ID) {}

bool CorsairApplication::show_splash(const char *text, uint8_t percent) {
    if (!lvgl_port_lock(1000)) return false;
    splash_.set_status(text);
    splash_.set_progress(percent);
    lvgl_port_unlock();
    return true;
}

esp_err_t CorsairApplication::start() {
    esp_err_t err = hardware_.init();
    if (err != ESP_OK) return err;

    // Settings first: theme and brightness must be in place before the
    // splash is drawn. Defaults are used when nothing valid is stored.
    SettingsStore::load(settings_);
    apply_look(settings_);
    hardware_.set_brightness(settings_.brightness_mode == CorsairSettings::BrightnessMode::AUTO,
                             settings_.brightness_percent);
    if (!lvgl_port_lock(1000)) return ESP_ERR_TIMEOUT;
    splash_.create();
    splash_.show();
    lvgl_port_unlock();

    show_splash("Iniciando radio...", 30);
    err = link_.init();
    if (err != ESP_OK) {
        show_splash("Falha na comunicacao", 50);
        return err;
    }

    show_splash("Iniciando painel...", 80);
    err = start_dashboard();
    if (err != ESP_OK) return err;

    // The dashboard does not wait for the vehicle: the handshake keeps
    // retrying in the background and the dashboard shows an "ECU not
    // found" alert until valid telemetry arrives.
    err = discovery_.start(&CorsairApplication::vehicle_connected_callback, this);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Vehicle discovery failed to start (%s)", esp_err_to_name(err));
    DBG_LOGI(TAG, "Application started; searching for vehicle");
    return ESP_OK;
}

// Runs on the discovery task once the vehicle bridge acknowledges. The
// dashboard is already running; the alert clears itself when telemetry flows.
bool CorsairApplication::vehicle_connected_callback(void *ctx) {
    (void)ctx;
    return true;
}

esp_err_t CorsairApplication::start_dashboard() {
    // Without this, FuelCalculator stays uncalibrated and all fuel values are NaN.
    if (!telemetry_.configure_fuel(FuelProfile::calculator_config(settings_.consumption_calibration)))
        ESP_LOGE(TAG, "Invalid fuel calibration; consumption unavailable");
    // Datalogger / alarms / timers / mixture map see every decoded frame.
    DataLogger::SdAccess sd { };
    sd.acquire = [](void *ctx) { return static_cast<HardwareService *>(ctx)->acquire_sd(); };
    sd.release = [](void *ctx) { return static_cast<HardwareService *>(ctx)->release_sd(); };
    sd.ctx = &hardware_;
    if (analytics_.start(sd, SDCard::present_) != ESP_OK)
        ESP_LOGE(TAG, "Datalogger unavailable; alarms and timers still run");
    analytics_.fuel_tank().set_calibration(settings_.consumption_calibration);
    telemetry_.set_frame_observer(&analytics_);
    screens_.attach_analytics(analytics_);
    if (!telemetry_.init(VehicleLink::VEHICLE_MAC)) {
        show_splash("Falha na telemetria", 100);
        return ESP_FAIL;
    }
    show_splash("Iniciando painel...", 100);
    if (!lvgl_port_lock(1000)) {
        telemetry_.stop();
        return ESP_ERR_TIMEOUT;
    }
    screens_.set_tank_capacity(settings_.tank_capacity_liters);
    wire_settings_screen();
    // Page control: order / hidden pages, and optionally reopen the last page.
    screens_.set_page_layout(settings_);
    uint8_t last = 0;
    const bool have_last = SettingsStore::load_last_page(last);
    const ScreenID start = settings_.resume_last_page && have_last ? static_cast<ScreenID>(last) : ScreenID::DASHBOARD;
    screens_.set_last_page_callback(&CorsairApplication::last_page_callback, this,
                                    have_last ? static_cast<ScreenID>(last) : ScreenID::DASHBOARD);
    screens_.init(start);     // loads the dashboard (then `start`)
    splash_.finish(nullptr);  // then free the splash (it is no longer active)
    lvgl_port_unlock();
    if (refresh_.start() != ESP_OK) {
        telemetry_.stop();
        ESP_LOGE(TAG, "Failed to start screen refresh task");
        return ESP_FAIL;
    }
    DBG_LOGI(TAG, "Telemetry and dashboard running");
    return ESP_OK;
}

void CorsairApplication::apply_look(const CorsairSettings &s) {
    static_assert(static_cast<int>(CorsairSettings::ThemeMode::COUNT) == static_cast<int>(ThemeType::COUNT),
                  "ThemeMode and ThemeType must stay in sync");
    theme_.set_theme(static_cast<ThemeType>(s.theme));
    theme_.set_appearance(s.appearance == CorsairSettings::Appearance::LIGHT ? ThemeAppearance::LIGHT : ThemeAppearance::DARK);
}

// Under the LVGL lock (called from start_dashboard).
void CorsairApplication::wire_settings_screen() {
    SettingsScreen &screen = screens_.settings_screen();
    screen.set_config(settings_);
    screen.set_save_callback(&CorsairApplication::settings_save_callback, this);
    screen.set_brightness_callback(&CorsairApplication::brightness_preview_callback, this);
    screen.set_brightness_level_provider(&CorsairApplication::brightness_level_callback, this,
                                         hardware_.brightness().sensor_available());
    // present_ = card detected at boot. mounted_ is not usable here: the
    // card is unmounted whenever the shared SPI bus is in touch mode.
    screen.set_sd_status(SDCard::present_, SDCard::present_ ? "detectado no boot" : nullptr);
    const esp_app_desc_t *app = esp_app_get_description();
    screen.set_firmware_version(app ? app->version : nullptr);
    screens_.fuel_screen().set_refuel_callback(&CorsairApplication::refuel_callback, this);
}

// Pushes a consumption factor to the fuel estimate and the tank tracker.
bool CorsairApplication::apply_calibration(float calibration) {
    if (!telemetry_.configure_fuel(FuelProfile::calculator_config(calibration))) {
        ESP_LOGE(TAG, "Fuel recalibration failed; keeping previous factor until reboot");
        return false;
    }
    analytics_.fuel_tank().set_calibration(calibration);
    return true;
}

// LVGL timer context: the page has stayed on screen long enough to keep.
void CorsairApplication::last_page_callback(ScreenID page, void *ctx) {
    (void)ctx;
    if (SettingsStore::save_last_page(static_cast<uint8_t>(page)) != ESP_OK)
        ESP_LOGW(TAG, "Could not store the last page");
}

FuelTank::RefuelOutcome CorsairApplication::refuel_callback(float liters, bool full, void *ctx) {
    return static_cast<CorsairApplication *>(ctx)->on_refuel(liters, full);
}

// Runs in the LVGL task (refuel panel SALVAR), LVGL lock already held.
FuelTank::RefuelOutcome CorsairApplication::on_refuel(float liters, bool full) {
    const uint32_t odometer = analytics_.maintenance().odometer_km();
    FuelTank::RefuelOutcome outcome =
        analytics_.fuel_tank().record_refuel(liters, full, settings_.tank_capacity_liters, odometer);
    if (outcome.calibration != FuelTank::Calibration::APPLIED)
        return outcome;

    // Full-to-full result: it becomes the Settings factor (CAL. CONS.).
    CorsairSettings next = settings_;
    next.consumption_calibration = outcome.new_calibration;
    next.sanitize();
    if (SettingsStore::save(next) != ESP_OK)
        ESP_LOGE(TAG, "Could not store the new consumption factor");
    if (apply_calibration(next.consumption_calibration)) {
        settings_ = next;
        screens_.settings_screen().set_config(settings_);
        DBG_LOGI(TAG, "Consumption factor auto-calibrated to %.2f", static_cast<double>(next.consumption_calibration));
    } else {
        outcome.calibration = FuelTank::Calibration::OUT_OF_RANGE; // shown as "factor kept"
    }
    return outcome;
}

void CorsairApplication::brightness_preview_callback(bool auto_mode, uint8_t percent, void *ctx) {
    static_cast<CorsairApplication *>(ctx)->hardware_.set_brightness(auto_mode, percent);
}

uint8_t CorsairApplication::brightness_level_callback(void *ctx) {
    return static_cast<CorsairApplication *>(ctx)->hardware_.brightness().current_percent();
}

SettingsScreen::SaveResult CorsairApplication::settings_save_callback(const CorsairSettings &settings, void *ctx) {
    return static_cast<CorsairApplication *>(ctx)->on_settings_save(settings);
}

// Runs in the LVGL task (SALVAR click), LVGL lock already held.
SettingsScreen::SaveResult CorsairApplication::on_settings_save(const CorsairSettings &requested) {
    CorsairSettings next = requested;
    next.sanitize();

    if (SettingsStore::save(next) != ESP_OK)
        return SettingsScreen::SaveResult::FAILED;

    const bool restart = !next.same_look(settings_);
    const bool pages_changed = !next.same_pages(settings_);
    const bool calibration_changed =
        std::fabs(next.consumption_calibration - settings_.consumption_calibration) >= 0.005f;

    hardware_.set_brightness(next.brightness_mode == CorsairSettings::BrightnessMode::AUTO,
                             next.brightness_percent);
    screens_.set_tank_capacity(next.tank_capacity_liters);
    if (pages_changed)
        screens_.set_page_layout(next);
    // Recalibrating resets the trip so old and new estimates never mix.
    if (calibration_changed)
        apply_calibration(next.consumption_calibration);

    settings_ = next;

    if (restart) {
        // ThemeManager cannot restyle screens that already exist; reboot so
        // every screen is built with the new palette. Short delay lets the
        // "REINICIANDO" caption render first.
        DBG_LOGI(TAG, "Theme changed; restarting");
        lv_timer_t *timer = lv_timer_create([](lv_timer_t *) { esp_restart(); }, 700, nullptr);
        lv_timer_set_repeat_count(timer, 1);
        return SettingsScreen::SaveResult::RESTARTING;
    }
    return SettingsScreen::SaveResult::SAVED;
}
