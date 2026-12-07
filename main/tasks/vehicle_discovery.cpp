#include "vehicle_discovery.hpp"
#include <cstring>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_now.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "VEHICLE_DISCOVERY";
VehicleDiscovery *VehicleDiscovery::active_ = nullptr;
VehicleDiscovery::VehicleDiscovery(Datalink &link, const uint8_t *mac,
                                   uint8_t dashboard_id, uint8_t vehicle_id)
    : link_(link), mac_(mac), dashboard_id_(dashboard_id), vehicle_id_(vehicle_id) {}

esp_err_t VehicleDiscovery::start(ConnectedCallback on_connected, void *context) {
    if (active_ || task_ || !on_connected || !context || !mac_) return ESP_ERR_INVALID_ARG;
    on_connected_ = on_connected;
    context_ = context;
    token_.store(esp_random());
    received_.store(false);
    active_ = this; // Datalink currently provides a context-free callback.
    link_.register_handshake_callback(&VehicleDiscovery::handshake_callback);
    if (xTaskCreate(&VehicleDiscovery::task_entry, "vehicle_discovery", 4096,
                    this, 5, &task_) != pdPASS) {
        active_ = nullptr;
        task_ = nullptr;
        return ESP_FAIL;
    }
    return ESP_OK;
}
void VehicleDiscovery::handshake_callback(const uint8_t *mac,
        Datalink::MessageType type, const Datalink::HandshakePayload &payload) {
    if (active_) active_->on_handshake(mac, type, payload);
}
void VehicleDiscovery::on_handshake(const uint8_t *mac,
        Datalink::MessageType type, const Datalink::HandshakePayload &payload) {
    if (type != Datalink::MessageType::HandshakeAck || !mac) return;
    if (std::memcmp(mac, mac_, ESP_NOW_ETH_ALEN) != 0) return;
    if (payload.device_id != vehicle_id_ || payload.magic_token != token_.load()) return;
    received_.store(true);
}
void VehicleDiscovery::task_entry(void *arg) {
    auto *self = static_cast<VehicleDiscovery *>(arg);
    self->run();
    self->task_ = nullptr;
    vTaskDelete(nullptr);
}
void VehicleDiscovery::run() {
    unsigned attempts = 0;
    while (true) {
        received_.store(false);
        ++attempts;
        DBG_LOGI(TAG, "Vehicle handshake attempt %u", attempts);
        if (!link_.send_handshake_request(mac_, token_.load(), dashboard_id_)) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        const TickType_t started = xTaskGetTickCount();
        while (!received_.load() &&
               (xTaskGetTickCount() - started) < pdMS_TO_TICKS(1500)) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        if (!received_.load()) {
            ESP_LOGW(TAG, "No vehicle ACK; retrying");
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        DBG_LOGI(TAG, "Vehicle handshake accepted");
        if (!on_connected_(context_)) {
            ESP_LOGE(TAG, "Vehicle connected, but application startup failed");
        }
        return;
    }
}
