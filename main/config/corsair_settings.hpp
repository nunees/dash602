#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "page_layout.hpp"

// User-adjustable settings. Persisted by SettingsStore with an explicit,
// versioned field encoding, never as a raw struct dump.
struct CorsairSettings {
    // Same numeric values as ThemeType (theme.hpp); stored in NVS as-is.
    enum class ThemeMode : uint8_t { AMBER = 0, COLORFUL = 1, SPORT = 2, ELECTRIC = 3, AURORA = 4, COUNT = 5 };
    enum class Units : uint8_t { METRIC = 0, IMPERIAL = 1 };
    enum class Appearance : uint8_t { DARK = 0, LIGHT = 1 };
    // AUTO follows the ambient-light sensor (LDR, GPIO34); MANUAL uses brightness_percent.
    enum class BrightnessMode : uint8_t { MANUAL = 0, AUTO = 1 };
    // Main page layout (Settings > PAGINAS, first row). Stored by value.
    enum class DashboardStyle : uint8_t { CLASSIC = 0, RACE = 1 };

    static constexpr uint8_t MIN_BRIGHTNESS = 10;
    static constexpr float MIN_TANK_L = 10.0f, MAX_TANK_L = 120.0f;
    static constexpr float MIN_CAL = 0.50f, MAX_CAL = 2.00f;

    ThemeMode theme = ThemeMode::AMBER;
    Units units = Units::METRIC;
    uint8_t brightness_percent = 80;
    BrightnessMode brightness_mode = BrightnessMode::AUTO;
    float tank_capacity_liters = 46.0f;
    // Multiplies the injector-based fuel estimate: measured / estimated
    // litres from a full-tank refuel.
    float consumption_calibration = 1.0f;
    Appearance appearance = Appearance::DARK;

    // Page control: swipe order, hidden pages (bit = ScreenID value) and
    // whether to reopen the last page used at power-on.
    PageLayout::Order page_order = PageLayout::DEFAULT_ORDER;
    uint16_t hidden_pages = 0;
    bool resume_last_page = false;
    DashboardStyle dashboard_style = DashboardStyle::CLASSIC;

    // Forces every field into its valid range; safe on corrupted input.
    void sanitize()
    {
        if (static_cast<uint8_t>(theme) >= static_cast<uint8_t>(ThemeMode::COUNT)) theme = ThemeMode::AMBER;
        if (appearance != Appearance::DARK && appearance != Appearance::LIGHT) appearance = Appearance::DARK;
        if (units != Units::METRIC && units != Units::IMPERIAL) units = Units::METRIC;
        if (brightness_mode != BrightnessMode::MANUAL && brightness_mode != BrightnessMode::AUTO) brightness_mode = BrightnessMode::MANUAL;
        brightness_percent = static_cast<uint8_t>(std::clamp<int>(brightness_percent, MIN_BRIGHTNESS, 100));
        if (!std::isfinite(tank_capacity_liters)) tank_capacity_liters = 46.0f;
        tank_capacity_liters = std::clamp(tank_capacity_liters, MIN_TANK_L, MAX_TANK_L);
        if (!std::isfinite(consumption_calibration)) consumption_calibration = 1.0f;
        consumption_calibration = std::clamp(consumption_calibration, MIN_CAL, MAX_CAL);
        if (!PageLayout::valid_order(page_order)) page_order = PageLayout::DEFAULT_ORDER;
        hidden_pages = static_cast<uint16_t>(hidden_pages & PageLayout::ALL_PAGES & ~PageLayout::ALWAYS_VISIBLE);
        if (dashboard_style != DashboardStyle::CLASSIC && dashboard_style != DashboardStyle::RACE)
            dashboard_style = DashboardStyle::CLASSIC;
    }

    bool same_pages(const CorsairSettings &o) const
    {
        return page_order == o.page_order && hidden_pages == o.hidden_pages && resume_last_page == o.resume_last_page &&
               dashboard_style == o.dashboard_style;
    }

    bool same_look(const CorsairSettings &o) const { return theme == o.theme && appearance == o.appearance; }
};
