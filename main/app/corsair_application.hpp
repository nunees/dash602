#pragma once
#include "esp_err.h"
#include "hardware_service.hpp"
#include "vehicle_link.hpp"
#include "vehicle_discovery.hpp"
#include "telemetry_refresh.hpp"
#include "theme_manager.hpp"
#include "splash_screen.hpp"
#include "dtc_manager.hpp"
#include "telemetry_manager.hpp"
#include "screen_manager.hpp"
#include "corsair_settings.hpp"
#include "vehicle_analytics.hpp"

// Composition root. This is the only class that knows the startup sequence.
class CorsairApplication final {
public:
    CorsairApplication();
    esp_err_t start();
private:
    static bool vehicle_connected_callback(void *ctx);
    esp_err_t start_dashboard();
    bool show_splash(const char *text, uint8_t percent);
    void apply_look(const CorsairSettings &settings);
    void wire_settings_screen();
    static SettingsScreen::SaveResult settings_save_callback(const CorsairSettings &settings, void *ctx);
    static void brightness_preview_callback(bool auto_mode, uint8_t percent, void *ctx);
    static uint8_t brightness_level_callback(void *ctx);
    SettingsScreen::SaveResult on_settings_save(const CorsairSettings &settings);
    static FuelTank::RefuelOutcome refuel_callback(float liters, bool full, void *ctx);
    FuelTank::RefuelOutcome on_refuel(float liters, bool full);
    bool apply_calibration(float calibration);
    static void last_page_callback(ScreenID page, void *ctx);
    CorsairSettings settings_ { };
    HardwareService hardware_;
    ThemeManager theme_;
    SplashScreen splash_;
    VehicleLink link_;
    DTCManager dtc_;
    TelemetryManager telemetry_;
    VehicleAnalytics analytics_;
    ScreenManager screens_;
    TelemetryRefresh refresh_;
    VehicleDiscovery discovery_;
};
