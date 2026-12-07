#pragma once

#include <cstddef>
#include <cstdint>

// EcuTelemetryData is nested inside Datalink, so its definition must be
// available to declare the strongly typed 41-byte overload below.
#include "datalink.hpp"

// Decoded 0xFC frame. Formulas and byte map: ecu/decoder/bytes.md
// (X14XE capture checked against a scanner).
struct EcuMeasurements
{
    float battery_voltage = 0.0f;   // byte 23  N / 10 [V]           (to check: may be swapped with 13)
    float coolant = 0.0f;           // byte 36  N * 0.75 - 40 [C]
    float coolant_v = 0.0f;         // byte 19  N * 5 / 256 [V]      sensor voltage
    uint16_t rpm = 0;               // byte 35  N * 25
    uint16_t desired_rpm = 0;       // byte 26  N * 6.25             desired idle RPM
    uint16_t speed = 0;             // byte 17  N [km/h]
    float throttle = 0.0f;          // byte 18  N / 2.55 [%]
    float tps_v = 0.0f;             // byte 21  N * 5 / 256 [V]      sensor voltage
    float map = 0.0f;               // byte 20  (N + 28.06) / 271 [bar]
    float map_v = 0.0f;             // byte 20  N * 5 / 256 [V]      same byte, as voltage
    float inject_ms = 0.0f;         // byte 12  N * 0.122 [ms]
    float iac = 0.0f;               // byte 13  N [steps]            (to check: may be swapped with 23)
    float oxygen = 0.0f;            // byte 22  N * 4.42 [mV] -> V
    float air_temp_v = 0.0f;        // byte 25  N * 5 / 256 [V]      sensor voltage
    float air_temp = 0.0f;          // byte 37  N * 0.75 - 40 [C]
    float ign_adv = 0.0f;           // byte 34  (N - 128) / 1.5 [deg]
    float atm_pressure = 0.0f;      // byte 40  (N + 28.06) / 271 [bar]
    bool coolant_verified = false;

    // Closed-loop fuel trims (GM): 128 = no correction.
    uint8_t o2_integrator = 128;    // byte 14  short term (integrator)
    float stft_percent = 0.0f;      //          (N - 128) / 1.28 [%]
    uint8_t blm = 128;              // byte 16  long term (block learn multiplier)
    float ltft_percent = 0.0f;      //          (N - 128) / 1.28 [%]
    uint8_t blm_cell = 0;           // byte 15  active BLM cell number

    uint8_t knock_pulses = 0;       // byte 29  (?) alternates 0x80 / 0x7F
    uint8_t ecu_identifier = 0;     // byte 33  (?) scanner "Identifier", shown in hex
    bool o2_rich = false;           // byte 31 bit 1: 1 = rich, 0 = lean
    // Two's complement checksum (byte 46): all 47 bytes sum to 0x00.
    bool checksum_ok = false;

    // Relay outputs from the ECU status bytes (31/32). *_known is false
    // while the bit is not mapped in EcuStatusBits (see below).
    bool fan_on = false;
    bool fan_known = false;
    bool fuel_pump_on = false;
    bool fuel_pump_known = false;
    bool fuel_pump_inferred = false; // true = derived from RPM, not a status bit
    uint8_t status_flags_31 = 0;
    uint8_t status_flags_32 = 0;
};

// Where the ECU reports its relay outputs inside frame bytes 31/32.
// Source: J2K, "Acessando a porta de diagnostico das Centrais DELCO MULTEC"
// (XpeedClub, 2006), 0xFC frame table: byte 32 bit 3 = fuel pump,
// bit 4 = radiator fan (1 = on). Bits counted from the LSB. Mask 0 = not mapped.
namespace EcuStatusBits
{
    inline constexpr uint8_t FAN_BYTE = 32;
    inline constexpr uint8_t FAN_MASK = 1u << 4; // 0x10
    inline constexpr uint8_t FUEL_PUMP_BYTE = 32;
    inline constexpr uint8_t FUEL_PUMP_MASK = 1u << 3; // 0x08
    // While FUEL_PUMP_MASK is 0 the pump is assumed on whenever the engine
    // turns: the ECU only keeps the relay closed while it sees RPM pulses.
    inline constexpr uint16_t PUMP_INFER_MIN_RPM = 25;
} // namespace EcuStatusBits

class EcuDecoder
{
public:
    // Length of the full 0xFC block, checksum included.
    static constexpr std::size_t FRAME_SIZE = 47;

    // Header + checksum check for a raw frame.
    static bool validate(const uint8_t *frame, std::size_t length);
    // (0x100 - sum of bytes 0..45) & 0xFF == byte 46, i.e. all 47 sum to 0.
    static bool checksum_valid(const uint8_t *frame, std::size_t length);

    // Raw 47-byte frame: rejected if the header or checksum is wrong.
    static bool decode(const uint8_t *frame, std::size_t length, EcuMeasurements &out);
    // ESP-NOW transport (same 47 bytes, named fields). Only the header is
    // required; checksum_ok reports whether the bridge's checksum matched.
    static bool decode(const Datalink::EcuTelemetryData &data, EcuMeasurements &out);

    static float battery(uint8_t value);
    static float coolant(uint8_t value);
    static float sensor_volts(uint8_t value); // N * 5 / 256 (0xFF -> 4.98 V)
    static uint16_t rpm(uint8_t value);
    static uint16_t desired_rpm(uint8_t value); // N * 6.25 (0x9C -> 975)
    static uint16_t speed(uint8_t value);
    static float throttle(uint8_t value);
    static float map(uint8_t value);
    static float inject_ms(uint8_t value);
    static float iac(uint8_t value);
    static float oxygen(uint8_t value);
    static float air_temp(uint8_t value);
    static float ign_adv(uint8_t value);
    static float atm_pressure(uint8_t value);
    static float fuel_trim_percent(uint8_t value); // (N - 128) / 1.28
    // Fills the relay fields from the raw status bytes; needs rpm set first.
    static void status_flags(uint8_t flags_31, uint8_t flags_32, EcuMeasurements &out);

private:
    static void decode_bytes(const uint8_t *frame, EcuMeasurements &out);
};
