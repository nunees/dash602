#pragma once

#include <array>
#include <cstdint>

// Page identity, shared by the UI and the stored settings (page order,
// hidden pages, last page). The numeric values are stored in NVS: never
// renumber them; add new pages before COUNT.
enum class ScreenID : uint8_t
{
    DASHBOARD = 0,
    FUEL = 1,
    DTC = 2,
    ENGINE = 3,
    MIXTURE = 4,
    GRAPHS = 5,
    PERFORMANCE = 6,
    DATALOGGER = 7,
    STATISTICS = 8,
    MAINTENANCE = 9,
    CONNECTIONS = 10,
    SETTINGS = 11,
    BATTERY = 12,
    COUNT
};

namespace PageLayout
{
constexpr uint8_t COUNT = static_cast<uint8_t>(ScreenID::COUNT);
using Order = std::array<uint8_t, COUNT>;

constexpr uint8_t id(ScreenID s) { return static_cast<uint8_t>(s); }
constexpr uint16_t bit(ScreenID s) { return static_cast<uint16_t>(1U << id(s)); }

// The dashboard always opens first; Settings can never be hidden (it is
// where pages are shown again).
constexpr uint16_t ALWAYS_VISIBLE = bit(ScreenID::DASHBOARD) | bit(ScreenID::SETTINGS);
constexpr uint16_t ALL_PAGES = static_cast<uint16_t>((1U << COUNT) - 1U);

// Swipe order (left = next).
constexpr Order DEFAULT_ORDER = {
    id(ScreenID::DASHBOARD), id(ScreenID::FUEL), id(ScreenID::DTC), id(ScreenID::ENGINE),
    id(ScreenID::BATTERY), id(ScreenID::MIXTURE), id(ScreenID::GRAPHS), id(ScreenID::PERFORMANCE),
    id(ScreenID::DATALOGGER), id(ScreenID::STATISTICS), id(ScreenID::MAINTENANCE),
    id(ScreenID::CONNECTIONS), id(ScreenID::SETTINGS),
};

// A permutation of every page with the dashboard first.
inline bool valid_order(const Order &order)
{
    if (order[0] != id(ScreenID::DASHBOARD))
        return false;
    uint16_t seen = 0;
    for (uint8_t page : order)
    {
        if (page >= COUNT || (seen & (1U << page)))
            return false;
        seen = static_cast<uint16_t>(seen | (1U << page));
    }
    return seen == ALL_PAGES;
}

// Short Portuguese name for the page list in Settings.
inline const char *title(uint8_t page)
{
    switch (static_cast<ScreenID>(page))
    {
        case ScreenID::DASHBOARD:   return "PAINEL";
        case ScreenID::FUEL:        return "COMBUSTIVEL";
        case ScreenID::DTC:         return "FALHAS (DTC)";
        case ScreenID::ENGINE:      return "MOTOR";
        case ScreenID::MIXTURE:     return "MISTURA";
        case ScreenID::GRAPHS:      return "GRAFICOS";
        case ScreenID::PERFORMANCE: return "PERFORMANCE";
        case ScreenID::DATALOGGER:  return "DATALOGGER";
        case ScreenID::STATISTICS:  return "ESTATISTICAS";
        case ScreenID::MAINTENANCE: return "MANUTENCAO";
        case ScreenID::CONNECTIONS: return "CONEXOES";
        case ScreenID::SETTINGS:    return "AJUSTES";
        case ScreenID::BATTERY:     return "BATERIA";
        case ScreenID::COUNT:
        default:                    return "?";
    }
}
} // namespace PageLayout
