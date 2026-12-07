#pragma once

#include "esp_err.h"
#include "corsair_settings.hpp"

// NVS persistence for CorsairSettings (namespace "corsair", key "settings").
// NVS is used instead of the SD card: it is always present and survives
// card removal. Each save is atomic at the NVS-commit level.
namespace SettingsStore
{
    // Fills `out` with stored values, or defaults when nothing valid is
    // stored. ESP_OK only when a stored record was read.
    esp_err_t load(CorsairSettings &out);
    esp_err_t save(const CorsairSettings &settings);

    // Last page shown (key "last_page"), for CorsairSettings::resume_last_page.
    // Kept apart from the settings record: it changes far more often.
    bool load_last_page(uint8_t &page);
    esp_err_t save_last_page(uint8_t page);
}
