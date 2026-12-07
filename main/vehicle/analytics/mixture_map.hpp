#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "telemetry_frame.hpp"

// RPM x MAP grid, like a programmable-ECU fuel table, accumulated while the
// engine is warm. Per cell: time spent, time the narrowband O2 read rich,
// and the time-weighted BLM / O2 integrator (GM fuel trims, 128 = neutral).
// Not thread-safe; the owner locks.
class MixtureMap
{
public:
    static constexpr std::size_t COLS = 8; // RPM
    static constexpr std::size_t ROWS = 6; // MAP (row 0 = lowest load)
    static constexpr std::size_t CELLS = COLS * ROWS;

    // Column upper edges (rpm) and row upper edges (kPa); the last is open.
    static constexpr std::array<uint16_t, COLS - 1> RPM_EDGES { 1000, 1500, 2000, 2500, 3000, 3500, 4500 };
    static constexpr std::array<uint8_t, ROWS - 1> KPA_EDGES { 35, 50, 65, 80, 95 };
    static const char *col_label(std::size_t col);
    static const char *row_label(std::size_t row);

    static constexpr float MIN_COOLANT_C = 75.0f; // open-loop warm-up is excluded
    static constexpr float MIN_CELL_SECONDS = 2.0f;

    struct Cell
    {
        float seconds = 0.0f;
        float rich_seconds = 0.0f; // O2 > 0.45 V
        float blm_ws = 0.0f;       // sum(blm * dt)
        float integ_ws = 0.0f;     // sum(integrator * dt)

        bool enough() const { return seconds >= MIN_CELL_SECONDS; }
        float blm() const { return blm_ws / seconds; }
        float integrator() const { return integ_ws / seconds; }
        float rich_percent() const { return 100.0f * rich_seconds / seconds; }
    };
    using Grid = std::array<Cell, CELLS>;

    // dt from the previous frame; returns the live cell or -1.
    int update(const TelemetryFrame &frame, float dt_s);
    void reset() { grid_ = Grid { }; live_ = -1; }

    const Grid &grid() const { return grid_; }
    void set_grid(const Grid &grid) { grid_ = grid; }
    int live_cell() const { return live_; }
    static int cell_of(uint16_t rpm, float map_kpa);

private:
    Grid grid_ { };
    int live_ = -1;
};
