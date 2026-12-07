#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Distance-based maintenance schedule. Pure data and arithmetic: no
// ESP-IDF, LVGL or locking (MaintenanceService owns those).
namespace Maintenance
{
constexpr std::size_t MAX_ITEMS = 8;
constexpr uint32_t MAX_KM = 999999;           // 6 digits, like the car's odometer
constexpr uint8_t MAX_KM_DIGITS = 6;
constexpr uint32_t MIN_INTERVAL_KM = 100;
constexpr uint32_t MAX_INTERVAL_KM = 300000;

// Stored in NVS by value: append new kinds before COUNT, never reorder.
enum class Kind : uint8_t
{
    ENGINE_OIL, OIL_FILTER, AIR_FILTER, FUEL_FILTER, SPARK_PLUGS, TIMING_BELT,
    BRAKE_PADS, BRAKE_FLUID, COOLANT, GEARBOX_OIL, TIRE_ROTATION, ALIGNMENT, OTHER,
    COUNT
};

const char *name(Kind kind);
uint32_t default_interval_km(Kind kind);
// Every name, '\n'-separated in Kind order (for an LVGL dropdown).
const char *kind_options();

struct Item
{
    bool used = false;
    Kind kind = Kind::ENGINE_OIL;
    uint32_t interval_km = 10000;
    uint32_t last_service_km = 0;  // odometer reading at the last service
};
using Items = std::array<Item, MAX_ITEMS>;

enum class State : uint8_t { OK = 0, DUE_SOON = 1, OVERDUE = 2 };

struct Status
{
    State state = State::OK;
    uint32_t due_km = 0;        // odometer reading at which it is due
    int64_t remaining_km = 0;   // negative = overdue by that much
    float used_ratio = 0.0f;    // 0..1 of the interval already driven
};

// Notice distance before due: 10% of the interval, at most 1000 km.
uint32_t warning_km(uint32_t interval_km);
Status evaluate(const Item &item, uint32_t odometer_km);
// Fixes out-of-range fields; returns false if the item is unusable.
bool sanitize(Item &item);
} // namespace Maintenance
