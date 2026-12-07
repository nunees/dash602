#include "settings_store.hpp"

#include <cstring>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "SETTINGS_STORE";

namespace {
constexpr const char *NAMESPACE = "corsair";
constexpr const char *KEY = "settings";
constexpr const char *KEY_LAST_PAGE = "last_page";
constexpr uint8_t VERSION = 4;

// Version 1 wire layout (little-endian, 15 bytes). Append new fields at the
// end and bump VERSION; older records keep defaults for the new fields.
struct __attribute__((packed)) RecordV1 {
    uint8_t version;
    uint8_t theme;
    uint8_t appearance;
    uint8_t units;
    uint8_t brightness_percent;
    float tank_capacity_liters;
    float consumption_calibration;
    uint16_t crc; // simple checksum over the bytes before it
};

// Version 2 (16 bytes): V1 fields + brightness_mode.
struct __attribute__((packed)) RecordV2 {
    uint8_t version;
    uint8_t theme;
    uint8_t appearance;
    uint8_t units;
    uint8_t brightness_percent;
    float tank_capacity_liters;
    float consumption_calibration;
    uint8_t brightness_mode;
    uint16_t crc;
};

// Version 3: V2 fields + page control.
struct __attribute__((packed)) RecordV3 {
    uint8_t version;
    uint8_t theme;
    uint8_t appearance;
    uint8_t units;
    uint8_t brightness_percent;
    float tank_capacity_liters;
    float consumption_calibration;
    uint8_t brightness_mode;
    uint8_t page_order[PageLayout::COUNT];
    uint16_t hidden_pages;
    uint8_t resume_last_page;
    uint16_t crc;
};

// Version 4: V3 fields + dashboard style.
struct __attribute__((packed)) RecordV4 {
    uint8_t version;
    uint8_t theme;
    uint8_t appearance;
    uint8_t units;
    uint8_t brightness_percent;
    float tank_capacity_liters;
    float consumption_calibration;
    uint8_t brightness_mode;
    uint8_t page_order[PageLayout::COUNT];
    uint16_t hidden_pages;
    uint8_t resume_last_page;
    uint8_t dashboard_style;
    uint16_t crc;
};

uint16_t checksum(const uint8_t *data, std::size_t length)
{
    // Fletcher-16: enough to reject torn or garbage records.
    uint16_t a = 0, b = 0;
    for (std::size_t i = 0; i < length; ++i) {
        a = static_cast<uint16_t>((a + data[i]) % 255);
        b = static_cast<uint16_t>((b + a) % 255);
    }
    return static_cast<uint16_t>((b << 8) | a);
}

// Each version's crc covers the bytes before it in that version's layout.
template <typename Record>
bool matches(const RecordV4 &buffer, std::size_t size, uint8_t version)
{
    if (size != sizeof(Record) || buffer.version != version)
        return false;
    Record r { };
    std::memcpy(&r, &buffer, sizeof(r));
    return r.crc == checksum(reinterpret_cast<const uint8_t *>(&r), offsetof(Record, crc));
}

esp_err_t ensure_nvs()
{
    // Wifi::init() also does this; calling it first here is harmless.
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition needs erase (%s)", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) err = nvs_flash_init();
    }
    return err;
}
} // namespace

esp_err_t SettingsStore::load(CorsairSettings &out)
{
    out = CorsairSettings { };

    esp_err_t err = ensure_nvs();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(err));
        return err;
    }

    nvs_handle_t handle;
    err = nvs_open(NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        // ESP_ERR_NVS_NOT_FOUND on first boot: namespace not created yet.
        DBG_LOGI(TAG, "No stored settings, using defaults");
        return err;
    }

    // Big enough for any known version; the size and version byte say which.
    RecordV4 record { };
    std::size_t size = sizeof(record);
    err = nvs_get_blob(handle, KEY, &record, &size);
    nvs_close(handle);

    if (err != ESP_OK) {
        DBG_LOGI(TAG, "No stored settings (%s), using defaults", esp_err_to_name(err));
        return err;
    }
    const bool v4 = matches<RecordV4>(record, size, 4);
    const bool v3 = !v4 && matches<RecordV3>(record, size, 3);
    const bool v2 = !v4 && !v3 && matches<RecordV2>(record, size, 2);
    const bool v1 = !v4 && !v3 && !v2 && matches<RecordV1>(record, size, 1);
    if (!v1 && !v2 && !v3 && !v4) {
        ESP_LOGW(TAG, "Stored settings invalid (size=%u ver=%u), using defaults",
                 static_cast<unsigned>(size), static_cast<unsigned>(record.version));
        return ESP_ERR_INVALID_CRC;
    }

    out.theme = static_cast<CorsairSettings::ThemeMode>(record.theme);
    out.appearance = static_cast<CorsairSettings::Appearance>(record.appearance);
    out.units = static_cast<CorsairSettings::Units>(record.units);
    out.brightness_percent = record.brightness_percent;
    out.tank_capacity_liters = record.tank_capacity_liters;
    out.consumption_calibration = record.consumption_calibration;
    // V1 had no auto mode: keep the brightness the user chose by hand.
    out.brightness_mode = (v2 || v3 || v4) ? static_cast<CorsairSettings::BrightnessMode>(record.brightness_mode)
                                           : CorsairSettings::BrightnessMode::MANUAL;
    // Before V3: default page order, nothing hidden. Before V4: CLASSIC.
    // The V3 fields sit at the same offsets in V4.
    if (v3 || v4) {
        std::memcpy(out.page_order.data(), record.page_order, PageLayout::COUNT);
        out.hidden_pages = record.hidden_pages;
        out.resume_last_page = record.resume_last_page != 0;
    }
    if (v4)
        out.dashboard_style = static_cast<CorsairSettings::DashboardStyle>(record.dashboard_style);
    out.sanitize();

    DBG_LOGI(TAG, "Loaded v%u: theme=%u mode=%u units=%u bright=%s/%u%% tank=%.1fL cal=%.2f",
             v4 ? 4U : v3 ? 3U : v2 ? 2U : 1U, static_cast<unsigned>(out.theme), static_cast<unsigned>(out.appearance),
             static_cast<unsigned>(out.units),
             out.brightness_mode == CorsairSettings::BrightnessMode::AUTO ? "auto" : "manual",
             static_cast<unsigned>(out.brightness_percent),
             static_cast<double>(out.tank_capacity_liters), static_cast<double>(out.consumption_calibration));
    return ESP_OK;
}

esp_err_t SettingsStore::save(const CorsairSettings &in)
{
    CorsairSettings settings = in;
    settings.sanitize();

    esp_err_t err = ensure_nvs();
    if (err != ESP_OK) return err;

    RecordV4 record { };
    record.version = VERSION;
    record.theme = static_cast<uint8_t>(settings.theme);
    record.appearance = static_cast<uint8_t>(settings.appearance);
    record.units = static_cast<uint8_t>(settings.units);
    record.brightness_percent = settings.brightness_percent;
    record.tank_capacity_liters = settings.tank_capacity_liters;
    record.consumption_calibration = settings.consumption_calibration;
    record.brightness_mode = static_cast<uint8_t>(settings.brightness_mode);
    std::memcpy(record.page_order, settings.page_order.data(), PageLayout::COUNT);
    record.hidden_pages = settings.hidden_pages;
    record.resume_last_page = settings.resume_last_page ? 1 : 0;
    record.dashboard_style = static_cast<uint8_t>(settings.dashboard_style);
    record.crc = checksum(reinterpret_cast<const uint8_t *>(&record), offsetof(RecordV4, crc));

    nvs_handle_t handle;
    err = nvs_open(NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }
    err = nvs_set_blob(handle, KEY, &record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);

    if (err != ESP_OK) ESP_LOGE(TAG, "Save failed: %s", esp_err_to_name(err));
    else DBG_LOGI(TAG, "Settings saved");
    return err;
}

bool SettingsStore::load_last_page(uint8_t &page)
{
    nvs_handle_t handle;
    if (nvs_open(NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return false;
    const bool ok = nvs_get_u8(handle, KEY_LAST_PAGE, &page) == ESP_OK && page < PageLayout::COUNT;
    nvs_close(handle);
    return ok;
}

esp_err_t SettingsStore::save_last_page(uint8_t page)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(handle, KEY_LAST_PAGE, page);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
