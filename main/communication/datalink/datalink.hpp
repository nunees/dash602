#pragma once

#include "esp_now.h"
#include <cstdint>
#include <functional>

class Datalink
{
public:
    enum class MessageType : uint8_t { Telemetry = 0x01, ConfigUpdate = 0x02, HandshakeReq = 0x03, HandshakeAck = 0x04, Ack = 0x05, TelemetryRequest = 0x06,
                                 // Vehicle bridge must answer by sending KW81 "02 05 F9" to the ECU.
                                 DtcClearRequest = 0x07 };

  struct __attribute__((packed)) EcuTelemetryData
    {
        // -------------------------------------------------
        // Bytes 0-1: Packet header
        // -------------------------------------------------

        uint8_t block_size; ///< Byte 0: ECU data block size.
        uint8_t data_type;  ///< Byte 1: ECU data block identifier.

        // -------------------------------------------------
        // Bytes 2-11: Diagnostic trouble codes
        // -------------------------------------------------

        uint8_t fault_codes_0;
        uint8_t fault_codes_1;
        uint8_t fault_codes_2;
        uint8_t fault_codes_3;
        uint8_t fault_codes_4; ///< Bytes 2-11: Raw fault code data.
        uint8_t fault_codes_5;
        uint8_t fault_codes_6;
        uint8_t fault_codes_7;
        uint8_t fault_codes_8;
        uint8_t fault_codes_9;

        // -------------------------------------------------
        // Bytes 12-20: Engine operating data
        // -------------------------------------------------

        uint8_t injector_pulse;         ///< Byte 12: Injector pulse data.
        uint8_t idle_actuator;          ///< Byte 13: Idle actuator position.
        uint8_t o2_integra;             ///< Byte 14: O2 integrator (short-term trim, 128 = 0 %).
        uint8_t blm_02_num;             ///< Byte 15: active BLM cell number.
        uint8_t blm_02_counter;         ///< Byte 16: BLM value (long-term trim, 128 = 0 %).
        uint8_t speed;                  ///< Byte 17: Raw vehicle speed.
        uint8_t throttle_position;      ///< Byte 18: Throttle position.
        uint8_t coolant_temperature_mv; ///< Byte 19: Coolant sensor voltage data.
        uint8_t map_sensor;             ///< Byte 20: MAP sensor value.

        uint8_t tps_voltage; ///< Byte 21: TPS sensor voltage, N * 5 / 256 V.

        // -------------------------------------------------
        // Bytes 22-25: Sensor measurements
        // -------------------------------------------------

        uint8_t lambda_sensor;        ///< Byte 22: Oxygen sensor reading.
        uint8_t battery_voltage;      ///< Byte 23: Battery voltage data.
        uint8_t reserved24;           ///< Byte 24: Reserved ECU data.
        uint8_t intake_air_sensor_mv; ///< Byte 25: Intake air sensor voltage data.

        // -------------------------------------------------
        // Bytes 26-30: Desired idle + reserved
        // -------------------------------------------
        uint8_t desired_rpm; ///< Byte 26: Desired idle RPM, N * 6.25 (0x9C -> 975 RPM).
        uint8_t reserved_27;
        uint8_t reserved_28;
        uint8_t knock_pulses; ///< Byte 29: probably knock pulses (0x80 / 0x7F).
        uint8_t reserved_30;  ///< Bytes 27-30: Reserved ECU data.

        // -------------------------------------------------
        // Bytes 31-33: ECU status
        // -------------------------------------------------

        uint8_t flags_31;    ///< Byte 31: ECU status flags.
        uint8_t flags_32;    ///< Byte 32: Additional ECU status flags.
        uint8_t reserved_33; ///< Byte 33: probably the ECU identifier (scanner shows 0x85).

        // -------------------------------------------------
        // Bytes 34-40: Engine information
        // -------------------------------------------------

        uint8_t ignition_advance;    ///< Byte 34: Ignition advance data.
        uint8_t engine_RPM;          ///< Byte 35: Raw engine RPM.
        uint8_t coolant_temperature; ///< Byte 36: Coolant temperature.
        uint8_t intake_temperature;  ///< Byte 37: Intake air temperature.

        uint8_t reserved_38; ///< Byte 38: run time counter, high byte (seconds).
        uint8_t reserved_39; ///< Byte 39: run time counter, low byte (+1 every second).

        uint8_t atmospheric_pressure; ///< Byte 40: Atmospheric pressure.

        // Unknown fields
        uint8_t tail_41, tail_42, tail_43; // 00 00 00
        uint8_t tail_44;                   // 0x0A in the first capture, unidentified
        uint8_t tail_45;                   // 00
        uint8_t checksum;                  // position 46
    };

    struct __attribute__((packed)) CarConfiguration
    {
        uint8_t logging_interval_ms;
        uint8_t launch_control_enabled;
        uint16_t target_rpm_limit;
        float fuel_trim_factor;
    };

    struct __attribute__((packed)) HandshakePayload
    {
        uint32_t magic_token;
        uint8_t device_id;
    };

    struct __attribute__((packed)) EspNowPacket
    {
        MessageType type;
        union
        {
            EcuTelemetryData telemetry;
            CarConfiguration config;
            HandshakePayload handshake;
        } payload;
    };

    using TelemetryCallback = std::function<void(const uint8_t *mac_addr, const EcuTelemetryData &telemetry)>;
    using ConfigCallback = std::function<void(const uint8_t *mac_addr, const CarConfiguration &config)>;
    // using HandshakeCallback = std::function<void(const uint8_t *mac_addr, const HandshakePayload &handshake)>;
    using HandshakeCallback = std::function<void(const uint8_t *mac_addr, MessageType type, const HandshakePayload &handshake)>;
    using DtcClearCallback = std::function<void(const uint8_t *mac_addr)>;
    using SendStatusCallback = std::function<void(const uint8_t *mac_addr, esp_now_send_status_t status)>;

    // Singleton Instance Access
    static Datalink *get_instance();

    // Lifecycle
    Datalink();
    ~Datalink();

    bool init();
    void deactivate();

    // Security & Pairing
    bool set_primary_master_key(const uint8_t *pmk);
    bool add_secure_peer(const uint8_t *peer_mac, const uint8_t *lmk, uint8_t channel = 0, wifi_interface_t iface = WIFI_IF_STA);
    bool send_handshake_request(const uint8_t *dest_mac, uint32_t token, uint8_t dev_id);
    bool send_handshake_ack(const uint8_t *dest_mac, uint32_t token, uint8_t dev_id);

    // Communication
    bool send_telemetry(const uint8_t *dest_mac, const EcuTelemetryData &telemetry);
    bool send_telemetry_request(const uint8_t *dest_mac);
    bool send_dtc_clear_request(const uint8_t *dest_mac);
    bool send_config(const uint8_t *dest_mac, const CarConfiguration &config);

    // Callbacks Registration
    void register_telemetry_callback(TelemetryCallback cb);
    void register_config_callback(ConfigCallback cb);
    void register_handshake_callback(HandshakeCallback cb);
    void register_send_status_callback(SendStatusCallback cb);
    void register_dtc_clear_callback(DtcClearCallback cb);

private:
    static constexpr const char *TAG = "DATALINK";

    inline static Datalink *s_instance = nullptr;

    TelemetryCallback m_telemetry_cb = nullptr;
    ConfigCallback m_config_cb = nullptr;
    HandshakeCallback m_handshake_cb = nullptr;
    SendStatusCallback m_send_status_cb = nullptr;
    DtcClearCallback m_dtc_clear_cb = nullptr;

    // Updated C-to-C++ Callback Bridge for modern ESP-IDF
    static void esp_now_send_callback_proxy(const esp_now_send_info_t *tx_info, esp_now_send_status_t status);
    static void esp_now_recv_callback_proxy(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len);
};
