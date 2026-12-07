#pragma once

#include <cstddef>
#include <cstdint>

#include "dtc_mapper.hpp"
#include "datalink.hpp"

// OPTIONAL replacement for existing DTCManager. This class does not decode
// unknown bits into numeric GM codes or touch LVGL/FreeRTOS. Single-writer
// use: call update() from the telemetry processing task, not an ESP-NOW ISR.
class DTCManager
{
public:
    struct DtcFlag
    {
        uint8_t byte_offset = 0; // Absolute ALDL source-frame byte 2..11
        uint8_t bit_index = 0;
    };

    struct Snapshot
    {
        DtcMapper::Bytes raw{};
        bool valid = false;
        uint32_t revision = 0;
        unsigned active_flag_count = 0;
    };

    // true: expected transport header/layout and a new valid reading.
    // false: invalid input; last valid sample remains available to inspect.
    bool update(const Datalink::EcuTelemetryData &data);

    // Pure input path for local tests and already-validated raw flag bytes.
    // Does NOT validate an ECU checksum or imply a successful DTC scan.
    void update_flags(const DtcMapper::Bytes &flags);

    bool valid() const { return valid_; }
    bool changed() const { return changed_; }
    std::size_t count() const { return DtcMapper::count_set_bits(raw_); }
    Snapshot snapshot() const;

    template <typename Callback>
    void for_each_active(Callback callback) const
    {
        if (!valid_) return;
        DtcMapper::for_each_set_bit(raw_, [&](DtcMapper::FlagPosition pos) {
            callback(DtcFlag{pos.aldl_byte, pos.bit_index});
        });
    }

private:
    DtcMapper::Bytes raw_{};
    bool valid_ = false;
    bool changed_ = false;
    uint32_t revision_ = 0;
};
