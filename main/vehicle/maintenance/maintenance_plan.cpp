#include "maintenance_plan.hpp"

#include <algorithm>

namespace Maintenance
{
namespace {
struct Entry
{
    const char *name;
    uint32_t interval_km;
};

// Same order as Kind. Typical intervals; the user can change each one.
constexpr Entry CATALOG[static_cast<std::size_t>(Kind::COUNT)] = {
    { "OLEO DO MOTOR",    10000 },
    { "FILTRO DE OLEO",   10000 },
    { "FILTRO DE AR",     15000 },
    { "FILTRO COMBUST.",  20000 },
    { "VELAS",            30000 },
    { "CORREIA DENTADA",  50000 },
    { "PASTILHAS FREIO",  30000 },
    { "FLUIDO DE FREIO",  20000 },
    { "ARREFECIMENTO",    40000 },
    { "OLEO DO CAMBIO",   60000 },
    { "RODIZIO PNEUS",    10000 },
    { "ALINHAMENTO",      10000 },
    { "OUTRO",            10000 },
};

constexpr const char *OPTIONS =
    "OLEO DO MOTOR\nFILTRO DE OLEO\nFILTRO DE AR\nFILTRO COMBUST.\nVELAS\nCORREIA DENTADA\n"
    "PASTILHAS FREIO\nFLUIDO DE FREIO\nARREFECIMENTO\nOLEO DO CAMBIO\nRODIZIO PNEUS\nALINHAMENTO\nOUTRO";

bool valid_kind(Kind kind) { return static_cast<uint8_t>(kind) < static_cast<uint8_t>(Kind::COUNT); }
} // namespace

const char *name(Kind kind)
{
    return valid_kind(kind) ? CATALOG[static_cast<std::size_t>(kind)].name : "?";
}

uint32_t default_interval_km(Kind kind)
{
    return valid_kind(kind) ? CATALOG[static_cast<std::size_t>(kind)].interval_km : 10000;
}

const char *kind_options() { return OPTIONS; }

uint32_t warning_km(uint32_t interval_km)
{
    return std::min<uint32_t>(1000, interval_km / 10);
}

Status evaluate(const Item &item, uint32_t odometer_km)
{
    Status s;
    if (!item.used || item.interval_km == 0)
        return s;
    s.due_km = item.last_service_km + item.interval_km;
    s.remaining_km = static_cast<int64_t>(s.due_km) - static_cast<int64_t>(odometer_km);
    const int64_t driven = static_cast<int64_t>(odometer_km) - static_cast<int64_t>(item.last_service_km);
    s.used_ratio = std::clamp(static_cast<float>(driven) / static_cast<float>(item.interval_km), 0.0f, 1.0f);
    if (s.remaining_km <= 0)
        s.state = State::OVERDUE;
    else if (s.remaining_km <= static_cast<int64_t>(warning_km(item.interval_km)))
        s.state = State::DUE_SOON;
    return s;
}

bool sanitize(Item &item)
{
    if (!item.used)
        return false;
    if (!valid_kind(item.kind))
        item.kind = Kind::OTHER;
    item.interval_km = std::clamp(item.interval_km, MIN_INTERVAL_KM, MAX_INTERVAL_KM);
    item.last_service_km = std::min(item.last_service_km, MAX_KM);
    return true;
}
} // namespace Maintenance
