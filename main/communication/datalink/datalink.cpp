/**
 * @file datalink.cpp
 * @brief ESP-NOW transport for the Corsair vehicle/dashboard modules.
 *
 * @details Registers unknown unicast destinations before sending so that
 * telemetry does not fail with ESP_ERR_ESPNOW_NOT_FOUND. Handshake senders
 * are also registered before an acknowledgment is queued.
 *
 * @warning Both devices need matching LMKs and a common Wi-Fi channel.
 * @warning Peer registration in the receive callback is retained for
 * compatibility; for production, defer peer-management work to an app task.
 * @warning Handshake packets are not proof of authenticated pairing.
 */

#include <cstring>
#include <cstddef>
#include <cstdint>
#include <string>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_now.h"

#include "datalink.hpp"
#include "keys.hpp"
#include "esp_wifi.h"
#include "debug_log.hpp"

static const char *TAG = "DATALINK";

// =========================================================
// Singleton
// =========================================================

Datalink *Datalink::get_instance() { return s_instance; }

Datalink::Datalink() { s_instance = this; }

Datalink::~Datalink() { deactivate(); }

// =========================================================
// Initialization
// =========================================================

bool Datalink::init()
{
    DBG_LOGI(TAG, "Initializing ESP-NOW communication...");

    if (s_instance != this)
    {
        s_instance = this;
    }

    esp_err_t err = esp_now_init();

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "ESP-NOW initialization failed: %s", esp_err_to_name(err));
        return false;
    }

    err = esp_now_register_send_cb(esp_now_send_callback_proxy);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Send callback registration failed: %s", esp_err_to_name(err));

        esp_now_deinit();
        return false;
    }

    err = esp_now_register_recv_cb(esp_now_recv_callback_proxy);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Receive callback registration failed: %s", esp_err_to_name(err));

        esp_now_unregister_send_cb();
        esp_now_deinit();
        return false;
    }

    DBG_LOGI(TAG, "ESP-NOW initialized successfully");

    return true;
}

// =========================================================
// Deactivation
// =========================================================

void Datalink::deactivate()
{
    esp_now_unregister_send_cb();
    esp_now_unregister_recv_cb();

    esp_err_t err = esp_now_deinit();

    if (err != ESP_OK && err != ESP_ERR_ESPNOW_NOT_INIT)
    {
        ESP_LOGW(TAG, "ESP-NOW deinitialization: %s", esp_err_to_name(err));
    }

    if (s_instance == this)
    {
        s_instance = nullptr;
    }
}

// =========================================================
// Security configuration
// =========================================================

bool Datalink::set_primary_master_key(const uint8_t *pmk)
{
    if (pmk == nullptr)
    {
        ESP_LOGE(TAG, "Invalid PMK pointer");
        return false;
    }

    esp_err_t err = esp_now_set_pmk(pmk);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to set PMK: %s", esp_err_to_name(err));
        return false;
    }

    DBG_LOGI(TAG, "Primary master key configured");

    return true;
}

// =========================================================
// Peer management
// =========================================================

bool Datalink::add_secure_peer(const uint8_t *peer_mac, const uint8_t *lmk, uint8_t channel, wifi_interface_t iface)
{
    if (peer_mac == nullptr)
    {
        ESP_LOGE(TAG, "Invalid peer MAC address");
        return false;
    }

    if (esp_now_is_peer_exist(peer_mac))
    {
        esp_err_t err = esp_now_del_peer(peer_mac);

        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "Failed to remove existing peer: %s", esp_err_to_name(err));
            return false;
        }
    }

    esp_now_peer_info_t peer_info = { };

    std::memcpy(peer_info.peer_addr, peer_mac, ESP_NOW_ETH_ALEN);

    peer_info.channel = channel;
    peer_info.ifidx = iface;
    peer_info.encrypt = (lmk != nullptr);

    if (lmk != nullptr)
    {
        std::memcpy(peer_info.lmk, lmk, ESP_NOW_KEY_LEN);
    }

    esp_err_t err = esp_now_add_peer(&peer_info);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to add peer: %s", esp_err_to_name(err));
        return false;
    }

    DBG_LOGI(TAG, "Peer registered: %02X:%02X:%02X:%02X:%02X:%02X", peer_mac[0], peer_mac[1], peer_mac[2], peer_mac[3], peer_mac[4], peer_mac[5]);

    return true;
}

// =========================================================
// Internal send helper
// =========================================================

/**
 * @brief Queue a unicast packet, registering an absent peer first.
 *
 * Missing peers caused ESP_ERR_ESPNOW_NOT_FOUND during telemetry sending.
 * Use the same LMK on both ESP32 devices. An existing peer is deliberately
 * left unchanged to avoid unexpectedly replacing its encryption settings.
 *
 * @note Call from an application task when possible. ESP-NOW send success
 * only means the frame was queued, not delivered to the application.
 */
static bool send_packet(const uint8_t *dest_mac, const Datalink::EspNowPacket &packet, size_t packet_size)
{
    if (dest_mac == nullptr)
    {
        ESP_LOGE(TAG, "Invalid destination MAC");
        return false;
    }

    if (packet_size == 0 || packet_size > ESP_NOW_MAX_DATA_LEN)
    {
        ESP_LOGE(TAG, "Invalid ESP-NOW payload length: %u", static_cast<unsigned>(packet_size));
        return false;
    }

    if (!esp_now_is_peer_exist(dest_mac))
    {
        Datalink *link = Datalink::get_instance();
        if (link == nullptr || !link->add_secure_peer(dest_mac, CUSTOM_LMK, 0, WIFI_IF_STA))
        {
            ESP_LOGE(TAG, "Cannot send: destination peer registration failed");
            return false;
        }
    }

    const esp_err_t err = esp_now_send(dest_mac, reinterpret_cast<const uint8_t *>(&packet), packet_size);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "ESP-NOW send to %02X:%02X:%02X:%02X:%02X:%02X failed: %s", dest_mac[0], dest_mac[1], dest_mac[2], dest_mac[3], dest_mac[4], dest_mac[5],
            esp_err_to_name(err));
        return false;
    }

    return true;
}

// =========================================================
// Handshake request
// =========================================================

bool Datalink::send_handshake_request(const uint8_t *dest_mac, uint32_t token, uint8_t dev_id)
{
    EspNowPacket packet = { };

    packet.type = MessageType::HandshakeReq;

    packet.payload.handshake = { token, dev_id };

    constexpr size_t packet_size = offsetof(EspNowPacket, payload) + sizeof(HandshakePayload);

    DBG_LOGI(TAG, "Sending handshake request. Token: 0x%08lX ID: %u", static_cast<unsigned long>(token), dev_id);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// Handshake acknowledgment
// =========================================================

bool Datalink::send_handshake_ack(const uint8_t *dest_mac, uint32_t token, uint8_t dev_id)
{
    EspNowPacket packet = { };

    packet.type = MessageType::HandshakeAck;

    packet.payload.handshake = { token, dev_id };

    constexpr size_t packet_size = offsetof(EspNowPacket, payload) + sizeof(HandshakePayload);

    DBG_LOGI(TAG, "Sending handshake ACK. Token: 0x%08lX ID: %u", static_cast<unsigned long>(token), dev_id);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// Configuration
// =========================================================

bool Datalink::send_config(const uint8_t *dest_mac, const CarConfiguration &config)
{
    EspNowPacket packet = { };

    packet.type = MessageType::ConfigUpdate;
    packet.payload.config = config;

    constexpr size_t packet_size = offsetof(EspNowPacket, payload) + sizeof(CarConfiguration);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// DTC clear request (bridge translates to KW81 "02 05 F9")
// =========================================================

bool Datalink::send_dtc_clear_request(const uint8_t *dest_mac)
{
    EspNowPacket packet = { };

    packet.type = MessageType::DtcClearRequest;

    constexpr size_t packet_size = offsetof(EspNowPacket, payload);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// Telemetry request
// =========================================================

bool Datalink::send_telemetry_request(const uint8_t *dest_mac)
{
    EspNowPacket packet = { };

    packet.type = MessageType::TelemetryRequest;

    constexpr size_t packet_size = offsetof(EspNowPacket, payload);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// Telemetry
// =========================================================

bool Datalink::send_telemetry(const uint8_t *dest_mac, const EcuTelemetryData &telemetry)
{
    EspNowPacket packet = { };

    packet.type = MessageType::Telemetry;
    packet.payload.telemetry = telemetry;

    constexpr size_t packet_size = offsetof(EspNowPacket, payload) + sizeof(EcuTelemetryData);

    return send_packet(dest_mac, packet, packet_size);
}

// =========================================================
// Callback registration
// =========================================================

void Datalink::register_telemetry_callback(TelemetryCallback cb) { m_telemetry_cb = cb; }

void Datalink::register_config_callback(ConfigCallback cb) { m_config_cb = cb; }

void Datalink::register_handshake_callback(HandshakeCallback cb) { m_handshake_cb = cb; }

void Datalink::register_send_status_callback(SendStatusCallback cb) { m_send_status_cb = cb; }
void Datalink::register_dtc_clear_callback(DtcClearCallback cb) { m_dtc_clear_cb = cb; }

// =========================================================
// Send callback proxy
// =========================================================

void Datalink::esp_now_send_callback_proxy(const esp_now_send_info_t *tx_info, esp_now_send_status_t status)
{
    if (tx_info == nullptr)
    {
        ESP_LOGE(TAG, "Invalid send callback information");
        return;
    }

    const uint8_t *mac = tx_info->des_addr;

    // ESP_LOGI(TAG, "ESP-NOW TX to %02X:%02X:%02X:%02X:%02X:%02X: %s", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], status == ESP_NOW_SEND_SUCCESS ? "DELIVERED" : "FAILED");

    if (s_instance && s_instance->m_send_status_cb)
    {
        s_instance->m_send_status_cb(tx_info->des_addr, status);
    }
}

// =========================================================
// Receive callback proxy
// =========================================================

void Datalink::esp_now_recv_callback_proxy(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len)
{
    // ESP_LOGI(TAG, "RX len=%d", len);
    // ESP_LOG_BUFFER_HEX_LEVEL(TAG, data, len, ESP_LOG_INFO);

    // -----------------------------------------------------
    // Validate incoming data
    // -----------------------------------------------------

    if (recv_info == nullptr || recv_info->src_addr == nullptr || data == nullptr || s_instance == nullptr || len < static_cast<int>(sizeof(MessageType)))
    {
        ESP_LOGW(TAG, "Invalid or incomplete packet");
        return;
    }

    // ESP_LOGI(TAG, "Packet received from %02X:%02X:%02X:%02X:%02X:%02X | Len: %d", recv_info->src_addr[0], recv_info->src_addr[1], recv_info->src_addr[2], recv_info->src_addr[3],
    //     recv_info->src_addr[4], recv_info->src_addr[5], len);

    // -----------------------------------------------------
    // Copy packet into aligned local storage
    // -----------------------------------------------------

    if (len > static_cast<int>(sizeof(EspNowPacket)))
    {
        ESP_LOGW(TAG, "Packet exceeds expected structure size");
        return;
    }

    EspNowPacket packet = { };

    std::memcpy(&packet, data, static_cast<size_t>(len));

    // ESP_LOGI(TAG, "Received message type: 0x%02X", static_cast<uint8_t>(packet.type));

    const size_t payload_length = static_cast<size_t>(len) - offsetof(EspNowPacket, payload);

    // -----------------------------------------------------
    // Dispatch message
    // -----------------------------------------------------

    switch (packet.type)
    {
            // =============================================
            // Telemetry
            // =============================================

        case MessageType::Telemetry: {
            if (payload_length < sizeof(EcuTelemetryData))
            {
                ESP_LOGE(TAG, "Incomplete telemetry size received!");
                return;
            }

            // Extract the telemetry data from the packet payload
            const EcuTelemetryData &telemetry = packet.payload.telemetry;

            ESP_LOGD(TAG, "Telemetry packet received");

            if (s_instance->m_telemetry_cb)
            {
                s_instance->m_telemetry_cb(recv_info->src_addr, packet.payload.telemetry);
            }

            break;
        }

            // =============================================
            // Configuration
            // =============================================

        case MessageType::ConfigUpdate: {
            if (payload_length < sizeof(CarConfiguration))
            {
                ESP_LOGW(TAG, "Incomplete configuration packet");
                return;
            }

            DBG_LOGI(TAG, "Configuration packet received");

            if (s_instance->m_config_cb)
            {
                s_instance->m_config_cb(recv_info->src_addr, packet.payload.config);
            }

            break;
        }

            // =============================================
            // Handshake request
            // =============================================

        case MessageType::HandshakeReq: {
            if (payload_length < sizeof(HandshakePayload))
                return;

            const HandshakePayload handshake = packet.payload.handshake;

            const uint8_t *dashboard_mac = recv_info->src_addr;

            DBG_LOGI(TAG, "Handshake request received from dashboard");

            if (!esp_now_is_peer_exist(dashboard_mac))
            {
                if (!s_instance->add_secure_peer(dashboard_mac, CUSTOM_LMK, 1, WIFI_IF_STA))
                {
                    ESP_LOGE(TAG, "Dashboard peer registration failed");
                    return;
                }
            }

            if (!s_instance->send_handshake_ack(dashboard_mac, handshake.magic_token, 0x02))
            {
                ESP_LOGE(TAG, "Handshake ACK transmission failed");
                return;
            }

            if (s_instance->m_handshake_cb)
            {
                s_instance->m_handshake_cb(dashboard_mac, packet.type, handshake);
            }

            break;
        }

            // =============================================
            // Handshake acknowledgment
            // =============================================

        case MessageType::HandshakeAck: {
            if (payload_length < sizeof(HandshakePayload))
            {
                ESP_LOGW(TAG, "Incomplete handshake ACK");
                return;
            }

            const HandshakePayload handshake = packet.payload.handshake;

            DBG_LOGI(TAG, "Handshake ACK received. Token: 0x%08lX ID: %u", static_cast<unsigned long>(handshake.magic_token), handshake.device_id);

            if (s_instance->m_handshake_cb)
            {
                s_instance->m_handshake_cb(recv_info->src_addr, packet.type, handshake);
            }

            break;
        }

            // =============================================
            // Telemetry request
            // =============================================

        case MessageType::TelemetryRequest: {
            DBG_LOGI(TAG, "Telemetry request received");

            break;
        }

            // =============================================
            // DTC clear request (handled by the vehicle bridge)
            // =============================================

        case MessageType::DtcClearRequest: {
            DBG_LOGI(TAG, "DTC clear request received");

            if (s_instance->m_dtc_clear_cb)
            {
                s_instance->m_dtc_clear_cb(recv_info->src_addr);
            }

            break;
        }

            // =============================================
            // Generic ACK
            // =============================================

        case MessageType::Ack: {
            DBG_LOGI(TAG, "Generic ACK received");

            break;
        }

            // =============================================
            // Unknown message
            // =============================================

        default: {
            ESP_LOGW(TAG, "Unknown message type: 0x%02X", static_cast<uint8_t>(packet.type));

            break;
        }
    }
}
