#include "mixture_map.hpp"

#include <cmath>

namespace {
constexpr float RICH_O2_V = 0.45f;   // narrowband switch point
constexpr float MAX_DT_S = 1.0f;     // ignore gaps (link hiccups)
constexpr uint16_t MIN_RPM = 500;
} // namespace

const char *MixtureMap::col_label(std::size_t col)
{
    static constexpr const char *LABELS[COLS] = { "<1k", "1.5", "2.0", "2.5", "3.0", "3.5", "4.5", "4.5+" };
    return col < COLS ? LABELS[col] : "";
}

const char *MixtureMap::row_label(std::size_t row)
{
    static constexpr const char *LABELS[ROWS] = { "35", "50", "65", "80", "95", "95+" };
    return row < ROWS ? LABELS[row] : "";
}

int MixtureMap::cell_of(uint16_t rpm, float map_kpa)
{
    if (!std::isfinite(map_kpa)) return -1;
    std::size_t col = COLS - 1;
    for (std::size_t i = 0; i < RPM_EDGES.size(); ++i)
        if (rpm < RPM_EDGES[i]) { col = i; break; }
    std::size_t row = ROWS - 1;
    for (std::size_t i = 0; i < KPA_EDGES.size(); ++i)
        if (map_kpa < KPA_EDGES[i]) { row = i; break; }
    return static_cast<int>(row * COLS + col);
}

int MixtureMap::update(const TelemetryFrame &f, float dt_s)
{
    const EcuMeasurements &m = f.m;
    const float map_kpa = m.map * 100.0f; // decoder returns bar
    live_ = m.rpm >= MIN_RPM ? cell_of(m.rpm, map_kpa) : -1;

    const bool warm = std::isfinite(m.coolant) && m.coolant >= MIN_COOLANT_C;
    const bool o2_ok = std::isfinite(m.oxygen) && m.oxygen >= 0.0f && m.oxygen <= 1.2f;
    if (live_ < 0 || !warm || !o2_ok || !(dt_s > 0.0f) || dt_s > MAX_DT_S)
        return live_;

    Cell &c = grid_[static_cast<std::size_t>(live_)];
    c.seconds += dt_s;
    if (m.oxygen > RICH_O2_V) c.rich_seconds += dt_s;
    c.blm_ws += static_cast<float>(m.blm) * dt_s;             // byte 16
    c.integ_ws += static_cast<float>(m.o2_integrator) * dt_s; // byte 14
    return live_;
}
