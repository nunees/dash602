#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "datalink.hpp"

// IMPORTANT: Only read bytes 2..11 if the current 41-byte transport has
// the original ALDL prefix and ten consecutive DTC flag bytes.
// The build will STOP if the transport layout changes. This does NOT verify
// the meaning of individual bits or assert that the frame has a checksum.
namespace DtcRawFlags
{
    using Transport = Datalink::EcuTelemetryData;
    using Bytes = std::array<uint8_t, 10>;

    static_assert(std::is_standard_layout<Transport>::value,
                  "EcuTelemetryData must be standard layout");
    static_assert(sizeof(Transport) == 47,
                  "Expected the existing 47-byte ESP-NOW transport");
    static_assert(offsetof(Transport, block_size) == 0,
                  "Unexpected ALDL size offset");
    static_assert(offsetof(Transport, data_type) == 1,
                  "Unexpected ALDL type offset");
    static_assert(offsetof(Transport, injector_pulse) == 12,
                  "Fault flag bytes 2..11 must precede injector_pulse");

    inline bool extract(const Transport &data, Bytes &out)
    {
        if (data.block_size != 0x2E || data.data_type != 0xFC)
            return false;

        // uint8_t aliases unsigned char on ESP-IDF targets.
        // ALDL positions 2..11 = ten fault flag bytes (NOT code IDs).
        const auto *bytes = reinterpret_cast<const uint8_t *>(&data);
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = bytes[2 + i];
        return true;
    }
} // namespace DtcRawFlags
