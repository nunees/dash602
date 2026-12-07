#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Pure C++17 KW81 (Delco/Opel Multec) DTC decoder. No ESP-IDF, LVGL, or I/O.
// Ported from docs/kw81/dtcs/ecu_dtc_1959.cpp; see docs/kw81/dtcs/dtc_kw81.md.
//
// The ten fault bytes of block 0xFC are packed in bit PAIRS:
//   low bit of the pair  = current ("atual", RAM X)
//   high bit of the pair = stored  ("armazenada", RAM Y)
// fault index = 8*k + b, where k = group and b = bit 0..7. Odd b lives in
// byte 2k, even b in byte 2k+1. The index -> two-digit code table is read
// from the ECU ROM (1959: $4C26, Corsa 27c256/FDST: $9401).
namespace Kw81Dtc
{
    constexpr std::size_t FLAG_BYTE_COUNT = 10;
    using Bytes = std::array<uint8_t, FLAG_BYTE_COUNT>;

    enum class Profile : uint8_t
    {
        ECU_1959, // 1959 and TI14BRNW (default; validated against OP-COM)
        CORSA,    // Corsa 27c256 and FDST
    };

    struct Fault
    {
        uint8_t code = 0;   // Two-digit blink code; 0 = empty slot in ROM table
        uint8_t index = 0;  // Index in the ROM table (8*k + bit)
        uint8_t byte_index = 0; // 0..9 within the fault bytes
        bool current = false;
        bool stored = false;
    };

    // Decodes every set bit pair, sorted by code (empty slots last).
    // Writes at most max_faults entries; returns the TOTAL number found,
    // which may be larger than max_faults (caller can flag truncation).
    std::size_t decode(const Bytes &flags, Fault *out, std::size_t max_faults,
                       Profile profile = Profile::ECU_1959);

    // Portuguese ASCII description (LVGL fonts have no accents), or nullptr
    // when the code is not documented in the J2K PDF.
    const char *description(uint8_t code);
} // namespace Kw81Dtc
