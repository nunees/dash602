#include "kw81_dtc_decoder.hpp"

#include <algorithm>

#include "dtc_database.hpp"

namespace Kw81Dtc
{
namespace
{
// Two-digit codes in ROM-table order (index = 8*k + bit). 0 = empty slot.
// 1959 / TI14BRNW: ROM $4C26 (48 bytes). Index 47 is empty on the TI.
constexpr uint8_t TABLE_1959[] = {
    22, 13, 24, 14, 33, 15, 34, 21, //  0..7
    19, 35, 93, 44, 55, 45, 75, 51, //  8..15
    92, 76, 42, 29, 64, 32, 49, 17, // 16..23
    69, 16, 71, 18, 52, 41, 53, 63, // 24..31
    87, 56, 88, 57, 83, 61, 84, 62, // 32..39
    43, 85, 47,  0, 66,  0, 28, 95, // 40..47
};

// Corsa 27c256 / FDST: ROM $9401 (40 bytes).
constexpr uint8_t TABLE_CORSA[] = {
    22, 13, 24, 14, 33, 15, 34, 21, //  0..7
    19, 35, 69, 44, 71, 45, 75, 51, //  8..15
    81, 76, 42, 29, 64, 32, 49, 25, // 16..23
    93, 94, 55, 31, 41, 43, 63, 66, // 24..31
    12,  0, 83,  0, 84,  0, 85,  0, // 32..39
};

struct Table
{
    const uint8_t *codes;
    std::size_t size;
};

Table table_for(Profile profile)
{
    switch (profile)
    {
        case Profile::CORSA: return {TABLE_CORSA, sizeof(TABLE_CORSA)};
        case Profile::ECU_1959: break;
    }
    return {TABLE_1959, sizeof(TABLE_1959)};
}

unsigned sort_key(const Fault &fault)
{
    return fault.code != 0 ? fault.code : 1000U;
}
} // namespace

std::size_t decode(const Bytes &flags, Fault *out, std::size_t max_faults,
                   Profile profile)
{
    if (out == nullptr) max_faults = 0;

    const Table table = table_for(profile);
    std::size_t total = 0;

    for (std::size_t index = 0; index < table.size; ++index)
    {
        const std::size_t group = index / 8;
        const unsigned bit = static_cast<unsigned>(index % 8);
        const unsigned current_bit = bit & ~1U;     // low bit of the pair
        const unsigned stored_bit = current_bit + 1; // high bit of the pair
        const std::size_t byte_index = (bit % 2 == 1) ? 2 * group : 2 * group + 1;
        if (byte_index >= flags.size()) continue;

        const uint8_t value = flags[byte_index];
        const bool current = (value >> current_bit) & 1U;
        const bool stored = (value >> stored_bit) & 1U;
        if (!current && !stored) continue;

        if (total < max_faults)
        {
            Fault &fault = out[total];
            fault.code = table.codes[index];
            fault.index = static_cast<uint8_t>(index);
            fault.byte_index = static_cast<uint8_t>(byte_index);
            fault.current = current;
            fault.stored = stored;
        }
        ++total;
    }

    const std::size_t written = std::min(total, max_faults);
    std::stable_sort(out, out + written, [](const Fault &a, const Fault &b) {
        const unsigned ka = sort_key(a), kb = sort_key(b);
        return ka != kb ? ka < kb : a.index < b.index;
    });
    return total;
}

const char *description(uint8_t code)
{
    const DTCType *dtc = DTCDatabase::find_by_code(code);
    return dtc != nullptr ? dtc->description : nullptr;
}
} // namespace Kw81Dtc
