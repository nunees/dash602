#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "lvgl.h"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"

struct TripStatistics {
    float total_distance_km = std::numeric_limits<float>::quiet_NaN();
    uint32_t engine_running_seconds = 0;
    float average_speed_kmh = std::numeric_limits<float>::quiet_NaN();
    float estimated_consumption_kml = std::numeric_limits<float>::quiet_NaN();
    float estimated_fuel_liters = std::numeric_limits<float>::quiet_NaN();
    uint32_t trip_count = 0;
    bool engine_time_valid = false;
    bool trip_count_valid = false;
    // Added for the time-split ring and data-quality pill.
    uint32_t moving_seconds = 0;
    float moving_average_speed_kmh = std::numeric_limits<float>::quiet_NaN();
    float fuel_coverage_percent = std::numeric_limits<float>::quiet_NaN();
};
struct TripRecord {
    char name[24]{};            // e.g. "Viagem 01"; provided by storage layer
    float distance_km = std::numeric_limits<float>::quiet_NaN();
    uint32_t duration_seconds = 0;
};

// Trip summary, same visual language as Dashboard / Fuel.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK    ( VIAGEM ATUAL )      TRIP / STATS|
//  |    .-~~~~~~~-.           +--------------------+  |
//  |   / TEMPO MOTOR\         | DISTANCIA          |  |
//  |  |   1h 05m     |        | 42.7 km            |  |
//  |  |  72% rodando |        +--------------------+  |
//  |   \ ======     /         | VEL. MEDIA  ====   |  |
//  |   rodando | parado       | 38 km/h            |  |
//  | [CONSUMO] [COMBUST.] [V. MOVIM.] [VIAGENS]       |
//  +--------------------------------------------------+
// The ring splits engine-on time into moving (filled) and idle (track).
class StatisticsScreen {
public:
    explicit StatisticsScreen(ThemeManager &theme) : theme_(theme) {}
    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    void update(const TripStatistics &stats);
    // Storage layer hook; only the count is shown until SD history exists.
    void set_trip_records(const TripRecord *records, std::size_t count);
    lv_obj_t *get_screen() const { return screen_; }
private:
    enum class Quality : uint8_t { NONE, NO_TRIP, PARTIAL, GOOD };
    static constexpr std::size_t MAX_RECORDS = 12;
    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *ring_ = nullptr;
    lv_obj_t *time_label_ = nullptr;
    lv_obj_t *split_label_ = nullptr;
    lv_obj_t *quality_pill_ = nullptr;
    GaugeTile distance_, avg_speed_;
    GaugeTile consumption_, fuel_, moving_speed_, trips_;
    std::array<TripRecord, MAX_RECORDS> records_{};
    std::size_t record_count_ = 0;
    bool records_set_ = false;
    TripStatistics last_ { };
    bool has_last_ = false;
    Quality quality_ = Quality::NONE;
    void set_quality(Quality quality);
    void render_trips();
};
