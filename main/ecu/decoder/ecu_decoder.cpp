#include "ecu_decoder.hpp"

#include <cstddef>
#include <cstdint>

static_assert(sizeof(Datalink::EcuTelemetryData) == 47,
              "ESP-NOW EcuTelemetryData must remain 47 bytes");
// decode_bytes() reads the transport struct as the raw ALDL block.
static_assert(offsetof(Datalink::EcuTelemetryData, injector_pulse) == 12, "byte 12");
static_assert(offsetof(Datalink::EcuTelemetryData, blm_02_counter) == 16, "byte 16");
static_assert(offsetof(Datalink::EcuTelemetryData, lambda_sensor) == 22, "byte 22");
static_assert(offsetof(Datalink::EcuTelemetryData, desired_rpm) == 26, "byte 26");
static_assert(offsetof(Datalink::EcuTelemetryData, flags_32) == 32, "byte 32");
static_assert(offsetof(Datalink::EcuTelemetryData, atmospheric_pressure) == 40, "byte 40");
static_assert(offsetof(Datalink::EcuTelemetryData, checksum) == 46, "byte 46");

bool EcuDecoder::checksum_valid(const uint8_t *frame, std::size_t length)
{
    if (frame == nullptr || length != FRAME_SIZE)
        return false;
    uint8_t sum = 0;
    for (std::size_t i = 0; i < length; ++i)
        sum = static_cast<uint8_t>(sum + frame[i]);
    return sum == 0;
}

bool EcuDecoder::validate(const uint8_t *frame, std::size_t length)
{
    return frame != nullptr && length == FRAME_SIZE && frame[0] == 0x2E && frame[1] == 0xFC &&
           checksum_valid(frame, length);
}

float EcuDecoder::battery(uint8_t value) { return static_cast<float>(value) / 10.0f; }
float EcuDecoder::coolant(uint8_t value) { return static_cast<float>(value) * 0.75f - 40.0f; }
float EcuDecoder::sensor_volts(uint8_t value) { return static_cast<float>(value) * 5.0f / 256.0f; }
uint16_t EcuDecoder::rpm(uint8_t value) { return static_cast<uint16_t>(value * 25U); }
uint16_t EcuDecoder::desired_rpm(uint8_t value) { return static_cast<uint16_t>(value * 25U / 4U); }
uint16_t EcuDecoder::speed(uint8_t value) { return static_cast<uint16_t>(value); }
float EcuDecoder::throttle(uint8_t value) { return static_cast<float>(value) / 2.55f; }
float EcuDecoder::map(uint8_t value) { return (static_cast<float>(value) + 28.06f) / 271.0f; }
float EcuDecoder::inject_ms(uint8_t value) { return static_cast<float>(value) * 0.122f; }
float EcuDecoder::iac(uint8_t value) { return static_cast<float>(value); }
float EcuDecoder::oxygen(uint8_t value) { return static_cast<float>(value) * 4.42f / 1000.0f; }
float EcuDecoder::air_temp(uint8_t value) { return static_cast<float>(value) * 0.75f - 40.0f; }
float EcuDecoder::ign_adv(uint8_t value) { return (static_cast<float>(value) - 128.0f) / 1.5f; }
float EcuDecoder::atm_pressure(uint8_t value) { return (static_cast<float>(value) + 28.06f) / 271.0f; }
float EcuDecoder::fuel_trim_percent(uint8_t value) { return (static_cast<float>(value) - 128.0f) / 1.28f; }

void EcuDecoder::status_flags(uint8_t flags_31, uint8_t flags_32, EcuMeasurements &out)
{
    using namespace EcuStatusBits;
    out.status_flags_31 = flags_31;
    out.status_flags_32 = flags_32;

    const auto pick = [&](uint8_t byte) { return byte == 32 ? flags_32 : flags_31; };

    out.fan_known = FAN_MASK != 0;
    out.fan_on = out.fan_known && (pick(FAN_BYTE) & FAN_MASK) != 0;

    if (FUEL_PUMP_MASK != 0)
    {
        out.fuel_pump_known = true;
        out.fuel_pump_inferred = false;
        out.fuel_pump_on = (pick(FUEL_PUMP_BYTE) & FUEL_PUMP_MASK) != 0;
    }
    else
    {
        out.fuel_pump_known = true;
        out.fuel_pump_inferred = true;
        out.fuel_pump_on = out.rpm >= PUMP_INFER_MIN_RPM;
    }
}

// The one place where byte positions meet formulas (see bytes.md).
void EcuDecoder::decode_bytes(const uint8_t *f, EcuMeasurements &out)
{
    EcuMeasurements d { };
    d.inject_ms = inject_ms(f[12]);
    d.iac = iac(f[13]);
    d.o2_integrator = f[14];
    d.stft_percent = fuel_trim_percent(f[14]);
    d.blm_cell = f[15];
    d.blm = f[16];
    d.ltft_percent = fuel_trim_percent(f[16]);
    d.speed = speed(f[17]);
    d.throttle = throttle(f[18]);
    d.coolant_v = sensor_volts(f[19]);
    d.map = map(f[20]);
    d.map_v = sensor_volts(f[20]);
    d.tps_v = sensor_volts(f[21]);
    d.oxygen = oxygen(f[22]);
    d.battery_voltage = battery(f[23]);
    d.air_temp_v = sensor_volts(f[25]);
    d.desired_rpm = desired_rpm(f[26]);
    d.knock_pulses = f[29];
    d.o2_rich = (f[31] & (1u << 1)) != 0; // bit 1 matches O2 > ~450 mV (bit 2 does not)
    d.ecu_identifier = f[33];
    d.ign_adv = ign_adv(f[34]);
    d.rpm = rpm(f[35]);
    d.coolant = coolant(f[36]);
    d.air_temp = air_temp(f[37]);
    d.atm_pressure = atm_pressure(f[40]);
    status_flags(f[31], f[32], d); // after rpm (pump inference uses it)
    d.checksum_ok = checksum_valid(f, FRAME_SIZE);
    out = d;
}

bool EcuDecoder::decode(const uint8_t *frame, std::size_t length, EcuMeasurements &out)
{
    if (!validate(frame, length))
        return false;
    decode_bytes(frame, out);
    out.coolant_verified = true;
    return true;
}

bool EcuDecoder::decode(const Datalink::EcuTelemetryData &data, EcuMeasurements &out)
{
    // The transport is the ALDL block byte for byte (offsets are pinned by
    // static_asserts in dtc_raw_flags.hpp and data_logger.cpp).
    if (data.block_size != 0x2E || data.data_type != 0xFC)
        return false;
    decode_bytes(reinterpret_cast<const uint8_t *>(&data), out);
    out.coolant_verified = false;
    return true;
}
