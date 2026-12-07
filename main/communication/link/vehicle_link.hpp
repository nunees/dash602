#pragma once
#include <cstdint>
#include "esp_err.h"
#include "wifi.hpp"
#include "datalink.hpp"

// Owns Wi-Fi + secure ESP-NOW setup, not discovery/retry policy.
class VehicleLink final {
public:
    // Brings up Wi-Fi (STA, fixed channel), ESP-NOW, the PMK and the
    // encrypted vehicle peer. Safe to call again: after success it is a
    // no-op; after a failure ESP-NOW is torn down and the retry reuses Wi-Fi.
    esp_err_t init();
    bool ready() const { return initialized_; }
    Datalink &datalink() { return datalink_; }

    static constexpr uint8_t VEHICLE_MAC[6] = {0x0C,0xDC,0x7E,0x5E,0x83,0xD8};
    static constexpr uint8_t VEHICLE_DEVICE_ID = 0x02;
    static constexpr uint8_t DASHBOARD_DEVICE_ID = 0x01;
    // Both boards must use the same channel; ESP-NOW frames on another
    // channel are never received.
    static constexpr uint8_t ESPNOW_CHANNEL = 1;

private:
    esp_err_t fail(esp_err_t err, bool datalink_started);

    Wifi wifi_;
    Datalink datalink_;
    bool initialized_ = false;
};
