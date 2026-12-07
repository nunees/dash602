#pragma once
#include <atomic>
#include <cstdint>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "datalink.hpp"

// Owns only discovery/handshake and retry. Never manipulates LVGL or telemetry.
class VehicleDiscovery final {
public:
    using ConnectedCallback = bool (*)(void *context);
    VehicleDiscovery(Datalink &link, const uint8_t *mac,
                     uint8_t dashboard_id, uint8_t vehicle_id);
    esp_err_t start(ConnectedCallback on_connected, void *context);
    VehicleDiscovery(const VehicleDiscovery&) = delete;
    VehicleDiscovery& operator=(const VehicleDiscovery&) = delete;
private:
    static void task_entry(void *arg);
    static void handshake_callback(const uint8_t *mac, Datalink::MessageType type,
                                   const Datalink::HandshakePayload &payload);
    void on_handshake(const uint8_t *mac, Datalink::MessageType type,
                      const Datalink::HandshakePayload &payload);
    void run();
    Datalink &link_;
    const uint8_t *mac_;
    uint8_t dashboard_id_;
    uint8_t vehicle_id_;
    std::atomic<uint32_t> token_{0};
    std::atomic<bool> received_{false};
    ConnectedCallback on_connected_ = nullptr;
    void *context_ = nullptr;
    TaskHandle_t task_ = nullptr;
    static VehicleDiscovery *active_;
};
