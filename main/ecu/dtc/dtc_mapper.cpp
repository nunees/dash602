#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Pure C++17 decoder helpers. No ESP-IDF, LVGL, or ECU writes.
namespace DtcMapper
{
    constexpr std::size_t FLAG_BYTE_COUNT = 10;
    using Bytes = std::array<uint8_t, FLAG_BYTE_COUNT>;

    // byte_index is 0..9 within the ten fault bytes.
    // aldl_byte is 2..11 if the original source frame begins 0x2E,0xFC.
    struct FlagPosition
    {
        uint8_t byte_index = 0;
        uint8_t bit_index = 0;
        uint8_t aldl_byte = 2;
    };

    struct Definition
    {
        uint8_t aldl_byte;       // source frame byte 2..11, NOT Monza MALF index
        uint8_t bit_index;       // 0..7
        uint16_t gm_code;
        const char *description;
    };

    // The Monza sketch has a DIFFERENT stream, and uses MALF1/MALF2/MALF3.
    // These entries are for COMPARISON ONLY, never for automated Corsa DTCs.
    struct MonzaReference
    {
        uint8_t malf_number;   // 1, 2, or 3 (not an ALDL frame offset)
        uint8_t bit_index;
        uint16_t gm_code;
        const char *description;
    };

    // No confirmed byte/bit -> GM-code mappings exist yet for this exact
    // Corsa/ALDL 0x2E 0xFC stream. Intentionally empty; see README.
    // Add a Definition only after independent ECU-specific validation.
    extern const std::array<Definition, 0> kVerifiedCorsaMappings;

    extern const std::array<MonzaReference, 14> kMonzaReference;

    const Definition *find_verified(uint8_t aldl_byte, uint8_t bit_index);
    const MonzaReference *find_monza_reference(uint8_t malf_number,
                                               uint8_t bit_index);
    unsigned count_set_bits(const Bytes &bytes);

    template <typename Callback>
    void for_each_set_bit(const Bytes &bytes, Callback callback)
    {
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            for (unsigned bit = 0; bit < 8U; ++bit)
            {
                if ((bytes[i] & static_cast<uint8_t>(1U << bit)) == 0)
                    continue;

                callback(FlagPosition{
                    static_cast<uint8_t>(i),
                    static_cast<uint8_t>(bit),
                    static_cast<uint8_t>(i + 2U)});
            }
        }
    }
}
