#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "esp_err.h"

// One-shot boot diagnostic: is there an I2C device (e.g. an add-on 24Cxx
// EEPROM) on the CYD's CN1 connector?
//
// On the ESP32-2432S028R every GPIO is taken by the display, touch, SD,
// LDR, RGB LED or speaker except GPIO22 and GPIO27 (CN1). The probe tries
// both wirings (SDA/SCL either way round), logs every address that ACKs and
// releases the pins. 24Cxx EEPROMs answer at 0x50-0x57.
//
// Harmless when nothing is connected (every address NACKs at once). If a
// line is held low the scan is skipped instead of timing out on each address.
namespace I2cProbe
{
constexpr int PIN_A = 22;
constexpr int PIN_B = 27;
constexpr std::size_t MAX_FOUND = 8;

struct Result
{
    bool lines_high = false;  // neither line held low
    bool scanned = false;
    int sda = -1;             // the wiring that answered
    int scl = -1;
    std::array<uint8_t, MAX_FOUND> addresses { };
    std::size_t count = 0;
    bool eeprom = false;      // something answered in 0x50..0x57
};

// Logs the outcome (WARN level, so it shows without debug mode).
Result scan();
} // namespace I2cProbe
