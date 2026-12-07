#include "vehicle_link.hpp"
#include "esp_log.h"
#include "esp_wifi.h"
#include "communication/datalink/keys.hpp"
#include "debug_log.hpp"

static constexpr const char *TAG = "VEHICLE_LINK";

#define MAC_FMT "%02X:%02X:%02X:%02X:%02X:%02X"
#define MAC_ARGS(m) (m)[0], (m)[1], (m)[2], (m)[3], (m)[4], (m)[5]

esp_err_t VehicleLink::init() {
    if (initialized_) {
        ESP_LOGW(TAG, "Link already initialized");
        return ESP_OK;
    }

    esp_err_t err = wifi_.init(WIFI_MODE_STA, ESPNOW_CHANNEL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi init failed: %s", esp_err_to_name(err));
        return fail(err, false);
    }

    // Wifi::set_channel only logs on failure; confirm the radio is really
    // on the ESP-NOW channel, otherwise discovery would just time out.
    const uint8_t channel = wifi_.get_channel();
    if (channel != ESPNOW_CHANNEL) {
        ESP_LOGE(TAG, "Radio on channel %u, expected %u", channel, ESPNOW_CHANNEL);
        return fail(ESP_ERR_INVALID_STATE, false);
    }

    uint8_t own_mac[6] { };
    if (wifi_.get_mac_address(own_mac, WIFI_IF_STA))
        ESP_LOGI(TAG, "Dashboard MAC " MAC_FMT " (register this on the vehicle bridge)", MAC_ARGS(own_mac));

    if (!datalink_.init()) {
        ESP_LOGE(TAG, "ESP-NOW init failed");
        return fail(ESP_FAIL, false);
    }
    if (!datalink_.set_primary_master_key(CUSTOM_PMK)) {
        ESP_LOGE(TAG, "ESP-NOW PMK setup failed");
        return fail(ESP_FAIL, true);
    }
    if (!datalink_.add_secure_peer(VEHICLE_MAC, CUSTOM_LMK, ESPNOW_CHANNEL, WIFI_IF_STA)) {
        ESP_LOGE(TAG, "Encrypted vehicle peer registration failed");
        return fail(ESP_FAIL, true);
    }

    initialized_ = true;
    DBG_LOGI(TAG, "Secure ESP-NOW link ready: vehicle " MAC_FMT " on channel %u", MAC_ARGS(VEHICLE_MAC), ESPNOW_CHANNEL);
    return ESP_OK;
}

esp_err_t VehicleLink::fail(esp_err_t err, bool datalink_started) {
    // Wi-Fi is left running on purpose: Wifi::deinit() does not destroy the
    // netif/event handler, so re-running Wifi::init() after it would create
    // a second default STA netif. A retry reuses the running radio instead.
    if (datalink_started)
        datalink_.deactivate();
    return err;
}
