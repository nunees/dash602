#include "statistics_screen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "STATISTICS_SCREEN";

namespace {
constexpr lv_coord_t RING_SIZE = 150;
constexpr lv_coord_t RING_X = 8;
constexpr lv_coord_t RING_Y = 26;
constexpr lv_coord_t RING_WIDTH = 10;
constexpr lv_coord_t COL_X = 166;
constexpr lv_coord_t COL_W = 320 - 6 - COL_X;
constexpr lv_coord_t TILE_H = 74;
constexpr lv_coord_t STRIP_Y = 182;
constexpr lv_coord_t STRIP_H = 52;
constexpr lv_coord_t STRIP_W = 74;
constexpr lv_coord_t STRIP_GAP = 4;
constexpr float SPEED_SCALE_KMH = 120.0f; // average-speed bar full scale

bool valid(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }

lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_add_flag(label, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return label;
}

void set_text(lv_obj_t *label, const char *text)
{
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0) lv_label_set_text(label, text);
}

void format_duration(char *b, std::size_t n, uint32_t s)
{
    if (s < 3600U)
        std::snprintf(b, n, "%02lu:%02lu", static_cast<unsigned long>(s / 60U), static_cast<unsigned long>(s % 60U));
    else
        std::snprintf(b, n, "%luh %02lum", static_cast<unsigned long>(s / 3600U), static_cast<unsigned long>((s % 3600U) / 60U));
}

bool same(float a, float b) { return a == b || (!std::isfinite(a) && !std::isfinite(b)); }

bool same(const TripStatistics &a, const TripStatistics &b)
{
    return same(a.total_distance_km, b.total_distance_km) && a.engine_running_seconds == b.engine_running_seconds &&
           same(a.average_speed_kmh, b.average_speed_kmh) && same(a.estimated_consumption_kml, b.estimated_consumption_kml) &&
           same(a.estimated_fuel_liters, b.estimated_fuel_liters) && a.trip_count == b.trip_count &&
           a.engine_time_valid == b.engine_time_valid && a.trip_count_valid == b.trip_count_valid &&
           a.moving_seconds == b.moving_seconds && same(a.moving_average_speed_kmh, b.moving_average_speed_kmh) &&
           same(a.fuel_coverage_percent, b.fuel_coverage_percent);
}
} // namespace

void StatisticsScreen::create()
{
    if (screen_) return;
    const Theme &t = theme_.get_theme();

    screen_ = lv_obj_create(nullptr);
    lv_obj_set_size(screen_, 320, 240);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen_, 0, 0);
    lv_obj_set_style_pad_all(screen_, 0, 0);
    lv_obj_set_style_radius(screen_, 0, 0);
    lv_obj_remove_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);

    // ---- Status bar -------------------------------------------------------
    // Fan / pump / check-engine icons sit at the top-left (HeaderStatus on
    // the top layer, shared by all screens); keep x < 84 free here.

    quality_pill_ = make_label(screen_, "SEM VIAGEM", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_style_bg_opa(quality_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(quality_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(quality_pill_, 8, 0);
    lv_obj_set_style_pad_ver(quality_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(quality_pill_, 1, 0);
    lv_obj_align(quality_pill_, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *section = make_label(screen_, "TRIP / STATS", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_align(section, LV_ALIGN_TOP_RIGHT, -9, 6);

    // ---- Time-split ring --------------------------------------------------
    ring_ = lv_arc_create(screen_);
    lv_obj_set_size(ring_, RING_SIZE, RING_SIZE);
    lv_obj_set_pos(ring_, RING_X, RING_Y);
    lv_obj_remove_style(ring_, nullptr, LV_PART_KNOB);
    lv_obj_remove_flag(ring_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(ring_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_pad_all(ring_, 0, 0);
    lv_obj_set_style_arc_width(ring_, RING_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring_, RING_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ring_, lv_color_hex(t.surface_alt), LV_PART_MAIN);
    lv_obj_set_style_arc_color(ring_, lv_color_hex(t.accent), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(ring_, true, LV_PART_INDICATOR);
    lv_arc_set_rotation(ring_, 135);
    lv_arc_set_bg_angles(ring_, 0, 270);
    lv_arc_set_range(ring_, 0, 100);
    lv_arc_set_value(ring_, 0);

    lv_obj_t *caption = make_label(screen_, "TEMPO MOTOR", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_style_text_letter_space(caption, 1, 0);
    lv_obj_align_to(caption, ring_, LV_ALIGN_CENTER, 0, -28);

    time_label_ = make_label(screen_, "--:--", &lv_font_montserrat_28, t.muted);
    lv_obj_set_width(time_label_, 112);
    lv_obj_set_style_text_align(time_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(time_label_, ring_, LV_ALIGN_CENTER, 0, -4);

    split_label_ = make_label(screen_, "", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_set_width(split_label_, 110);
    lv_obj_set_style_text_align(split_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(split_label_, ring_, LV_ALIGN_CENTER, 0, 20);

    // Legend in the ring's bottom opening.
    lv_obj_t *legend = make_label(screen_, "", &lv_font_montserrat_10, t.muted);
    lv_label_set_recolor(legend, true);
    char text[64];
    std::snprintf(text, sizeof(text), "#%06lX " LV_SYMBOL_PLAY "# rodando  #%06lX " LV_SYMBOL_PAUSE "# parado",
                  static_cast<unsigned long>(t.accent), static_cast<unsigned long>(t.surface_alt));
    lv_label_set_text(legend, text);
    lv_obj_align_to(legend, ring_, LV_ALIGN_BOTTOM_MID, 0, -2);

    // ---- Right column -----------------------------------------------------
    distance_.create(screen_, t, COL_X, RING_Y, COL_W, TILE_H, "DISTANCIA", &lv_font_montserrat_28, false);
    avg_speed_.create(screen_, t, COL_X, RING_Y + TILE_H + 4, COL_W, TILE_H, "VEL. MEDIA", &lv_font_montserrat_18, true);

    // ---- Bottom strip -----------------------------------------------------
    consumption_.create(screen_, t, 6 + 0 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "CONSUMO", &lv_font_montserrat_16, false);
    fuel_.create(screen_, t, 6 + 1 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "COMBUST.", &lv_font_montserrat_16, false);
    moving_speed_.create(screen_, t, 6 + 2 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "V. MOVIM.", &lv_font_montserrat_16, false);
    trips_.create(screen_, t, 6 + 3 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "VIAGENS", &lv_font_montserrat_16, false);

    for (GaugeTile *tile : { &distance_, &avg_speed_, &consumption_, &fuel_, &moving_speed_, &trips_ })
        tile->set_unavailable("--", t.muted);
    set_quality(Quality::NO_TRIP);
    DBG_LOGI(TAG, "Statistics screen created");
}

void StatisticsScreen::set_quality(Quality quality)
{
    if (quality == quality_ || !quality_pill_) return;
    quality_ = quality;
    const Theme &t = theme_.get_theme();
    const char *text = "SEM VIAGEM";
    uint32_t bg = t.surface_alt, fg = t.text_secondary;
    switch (quality)
    {
        case Quality::NO_TRIP: text = "SEM VIAGEM";    bg = t.surface_alt; fg = t.text_secondary; break;
        case Quality::PARTIAL: text = "DADOS PARCIAIS"; bg = t.warning;     fg = t.bg; break;
        case Quality::GOOD:    text = "VIAGEM ATUAL";  bg = t.accent;      fg = t.bg; break;
        default: break;
    }
    lv_label_set_text(quality_pill_, text);
    lv_obj_set_style_bg_color(quality_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(quality_pill_, lv_color_hex(fg), 0);
    lv_obj_align(quality_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void StatisticsScreen::update(const TripStatistics &s)
{
    if (!screen_) return;
    if (has_last_ && same(s, last_)) return; // refreshed every 250 ms
    last_ = s;
    has_last_ = true;

    const Theme &t = theme_.get_theme();
    char b[32];

    // ---- Ring: engine time split into moving / idle -----------------------
    if (s.engine_time_valid && s.engine_running_seconds > 0)
    {
        format_duration(b, sizeof(b), s.engine_running_seconds);
        set_text(time_label_, b);
        lv_obj_set_style_text_color(time_label_, lv_color_hex(t.primary), 0);
        const uint32_t moving = std::min(s.moving_seconds, s.engine_running_seconds);
        const int pct = static_cast<int>(std::lround(100.0 * moving / s.engine_running_seconds));
        if (lv_arc_get_value(ring_) != pct) lv_arc_set_value(ring_, pct);
        std::snprintf(b, sizeof(b), "%d%% rodando", pct);
        set_text(split_label_, b);
    }
    else
    {
        set_text(time_label_, "--:--");
        lv_obj_set_style_text_color(time_label_, lv_color_hex(t.muted), 0);
        if (lv_arc_get_value(ring_) != 0) lv_arc_set_value(ring_, 0);
        set_text(split_label_, "");
    }

    // ---- Right column -----------------------------------------------------
    if (valid(s.total_distance_km, 0.0f, 1e7f))
    {
        std::snprintf(b, sizeof(b), s.total_distance_km < 1000.0f ? "%.1f km" : "%.0f km", static_cast<double>(s.total_distance_km));
        distance_.set_value(b, t.primary);
    }
    else distance_.set_unavailable("--", t.muted);

    if (valid(s.average_speed_kmh, 0.0f, 300.0f))
    {
        std::snprintf(b, sizeof(b), "%.0f km/h", static_cast<double>(s.average_speed_kmh));
        avg_speed_.set_value(b, t.primary);
        avg_speed_.set_level(s.average_speed_kmh / SPEED_SCALE_KMH, t.accent_secondary);
    }
    else avg_speed_.set_unavailable("--", t.muted);

    // ---- Bottom strip -----------------------------------------------------
    if (valid(s.estimated_consumption_kml, 0.0f, 99.9f))
    {
        std::snprintf(b, sizeof(b), "%.1f km/l", static_cast<double>(s.estimated_consumption_kml));
        const float k = s.estimated_consumption_kml;
        consumption_.set_value(b, k >= 12.0f ? t.success : k < 7.0f ? t.warning : t.primary);
    }
    else consumption_.set_unavailable("--", t.muted);

    if (valid(s.estimated_fuel_liters, 0.0f, 1e5f))
    {
        std::snprintf(b, sizeof(b), s.estimated_fuel_liters < 10.0f ? "%.2f L" : "%.1f L", static_cast<double>(s.estimated_fuel_liters));
        fuel_.set_value(b, t.primary);
    }
    else fuel_.set_unavailable("--", t.muted);

    if (valid(s.moving_average_speed_kmh, 0.0f, 300.0f))
    {
        std::snprintf(b, sizeof(b), "%.0f km/h", static_cast<double>(s.moving_average_speed_kmh));
        moving_speed_.set_value(b, t.primary);
    }
    else moving_speed_.set_unavailable("--", t.muted);

    render_trips();

    // ---- Data quality: fuel figures need near-full calibrated coverage ----
    if (!valid(s.total_distance_km, 0.01f, 1e7f) && !(s.engine_time_valid && s.engine_running_seconds))
        set_quality(Quality::NO_TRIP);
    else if (valid(s.fuel_coverage_percent, 95.0f, 100.0f))
        set_quality(Quality::GOOD);
    else
        set_quality(Quality::PARTIAL);
}

void StatisticsScreen::set_trip_records(const TripRecord *records, std::size_t count)
{
    record_count_ = records ? std::min(count, MAX_RECORDS) : 0;
    for (std::size_t i = 0; i < record_count_; ++i) records_[i] = records[i];
    records_set_ = records != nullptr;
    render_trips();
}

void StatisticsScreen::render_trips()
{
    if (!screen_) return;
    const Theme &t = theme_.get_theme();
    char b[16];
    if (has_last_ && last_.trip_count_valid)
    {
        std::snprintf(b, sizeof(b), "%lu", static_cast<unsigned long>(last_.trip_count));
        trips_.set_value(b, t.primary);
    }
    else if (records_set_)
    {
        std::snprintf(b, sizeof(b), "%u", static_cast<unsigned>(record_count_));
        trips_.set_value(b, t.primary);
    }
    else trips_.set_unavailable("--", t.muted); // no SD trip history yet
}

void StatisticsScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = ring_ = time_label_ = split_label_ = quality_pill_ = nullptr;
    distance_ = avg_speed_ = consumption_ = fuel_ = moving_speed_ = trips_ = GaugeTile { };
    has_last_ = false;
    quality_ = Quality::NONE;
}
