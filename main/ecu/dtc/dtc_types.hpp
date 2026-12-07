#pragma once

#include <cstdint>

struct DTCType
{
    uint8_t code;
    const char *description;
    uint8_t byte_offset;
    uint8_t bit_index;
};