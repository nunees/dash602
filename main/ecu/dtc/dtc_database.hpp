#pragma once

#include <cstddef>
#include <cstdint>

#include "dtc_types.hpp"

class DTCDatabase
{
public:
    // Find a diagnostic code by its numeric identifier.
    static const DTCType *find_by_code(uint8_t code);

    // Find a diagnostic code by ECU byte and bit.
    static const DTCType *find_by_flag(
        uint8_t byte_offset,
        uint8_t bit_index
    );

    // Number of definitions.
    static size_t count();

    // Access a definition by index.
    static const DTCType *at(size_t index);
};