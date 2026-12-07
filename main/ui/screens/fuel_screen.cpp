#include "fuel_screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "debug_log.hpp"
#include "fuel_profile.hpp"

static constexpr const char *TAG = "FUEL_SCREEN";

namespace {
constexpr lv_coord_t SCREEN_WIDTH = 320;
constexpr lv_coord_t SCREEN_HEIGHT = 240;

// Ring: 150 px, left half of the screen, centred at (83, 101).
constexpr lv_coord_t RING_SIZE = 150;
constexpr lv_coord_t RING_X = 8;
constexpr lv_coord_t RING_Y = 26;
constexpr lv_coord_t RING_WIDTH = 10;
constexpr int32_t RING_ROTATION = 135;
constexpr int32_t RING_SWEEP = 270;
constexpr float RING_MAX_KML = 20.0f; // full scale
constexpr int32_t RING_STEPS = 200;   // 0.1 km/l resolution

constexpr lv_coord_t COL_X = 166;
constexpr lv_coord_t COL_W = SCREEN_WIDTH - 6 - COL_X;
constexpr lv_coord_t TILE_H = 74;
constexpr lv_coord_t STRIP_Y = 182;
constexpr lv_coord_t STRIP_H = 52;
constexpr lv_coord_t STRIP_W = 74;
constexpr lv_coord_t STRIP_GAP = 4;

// Consumption bands (km/l) for colours; typical 1.0-1.6 L petrol car.
constexpr float GOOD_KML = 12.0f;
constexpr float POOR_KML = 7.0f;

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
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(label, text);
}

lv_obj_t *make_arc(lv_obj_t *parent, lv_coord_t width, uint32_t track, uint32_t indicator)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, RING_SIZE, RING_SIZE);
    lv_obj_set_pos(arc, RING_X, RING_Y);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(arc, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_pad_all(arc, 0, 0);
    lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(track), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(indicator), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, RING_ROTATION);
    lv_arc_set_bg_angles(arc, 0, RING_SWEEP);
    return arc;
}

uint32_t kml_color(const Theme &t, float kml)
{
    return kml >= GOOD_KML ? t.success : kml < POOR_KML ? t.warning : t.accent;
}

// "12:34" under an hour, "1h 05m" after.
void format_duration(char *b, std::size_t n, uint32_t s)
{
    if (s < 3600U)
        std::snprintf(b, n, "%02lu:%02lu", static_cast<unsigned long>(s / 60U), static_cast<unsigned long>(s % 60U));
    else
        std::snprintf(b, n, "%luh %02lum", static_cast<unsigned long>(s / 3600U), static_cast<unsigned long>((s % 3600U) / 60U));
}
} // namespace

FuelScreen::FuelScreen(ThemeManager &theme_manager) : theme_manager_(theme_manager) { }

lv_obj_t *FuelScreen::get_screen() const { return screen_; }

void FuelScreen::create()
{
    if (screen_ != nullptr)
    {
        ESP_LOGW(TAG, "Fuel screen already created");
        return;
    }

    const Theme &t = theme_manager_.get_theme();
    screen_ = lv_obj_create(nullptr);
    if (screen_ == nullptr)
    {
        ESP_LOGE(TAG, "Failed to create fuel screen");
        return;
    }
    lv_obj_set_size(screen_, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen_, 0, 0);
    lv_obj_set_style_pad_all(screen_, 0, 0);
    lv_obj_set_style_radius(screen_, 0, 0);
    lv_obj_remove_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);

    // ---- Status bar (same as the dashboard) -------------------------------
    // Fan / pump / check-engine icons sit at the top-left (HeaderStatus on
    // the top layer, shared by all screens); keep x < 84 free here.

    rating_pill_ = make_label(screen_, "SEM DADOS", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_style_bg_opa(rating_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(rating_pill_, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_radius(rating_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(rating_pill_, 8, 0);
    lv_obj_set_style_pad_ver(rating_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(rating_pill_, 1, 0);
    lv_obj_align(rating_pill_, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *section = make_label(screen_, "FUEL / TRIP", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_align(section, LV_ALIGN_TOP_RIGHT, -9, 6);

    // ---- Eco ring -----------------------------------------------------------
    ring_ = make_arc(screen_, RING_WIDTH, t.surface_alt, t.accent);
    lv_arc_set_range(ring_, 0, RING_STEPS);
    lv_arc_set_value(ring_, 0);

    // Average marker: a short bright segment drawn over the ring.
    average_marker_ = make_arc(screen_, RING_WIDTH + 4, t.primary, t.primary);
    lv_obj_set_style_arc_opa(average_marker_, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(average_marker_, false, LV_PART_MAIN);
    lv_obj_add_flag(average_marker_, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *caption = make_label(screen_, "MEDIA", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_style_text_letter_space(caption, 2, 0);
    lv_obj_align_to(caption, ring_, LV_ALIGN_CENTER, 0, -34);

    average_label_ = make_label(screen_, "--.-", &lv_font_montserrat_42, t.muted);
    lv_obj_set_width(average_label_, 110);
    lv_obj_set_style_text_align(average_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(average_label_, ring_, LV_ALIGN_CENTER, 0, -4);

    average_unit_ = make_label(screen_, "km/l", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align_to(average_unit_, ring_, LV_ALIGN_CENTER, 0, 24);

    // Scale ends in the ring's bottom opening.
    lv_obj_t *lo = make_label(screen_, "0", &lv_font_montserrat_10, t.muted);
    lv_obj_align_to(lo, ring_, LV_ALIGN_BOTTOM_LEFT, 26, -12);
    lv_obj_t *hi = make_label(screen_, "20+", &lv_font_montserrat_10, t.muted);
    lv_obj_align_to(hi, ring_, LV_ALIGN_BOTTOM_RIGHT, -20, -12);

    // ---- Right column ---------------------------------------------------------
    consumed_.create(screen_, t, COL_X, RING_Y, COL_W, TILE_H, "CONSUMIDO", &lv_font_montserrat_18, true);
    // Tap the tank tile to register a refuel; the "+" shows it is a button.
    lv_obj_t *tank_card = consumed_.card();
    lv_obj_add_flag(tank_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(tank_card, lv_color_hex(t.surface_alt), LV_STATE_PRESSED);
    lv_obj_add_event_cb(tank_card, on_tank_clicked, LV_EVENT_CLICKED, this);
    lv_obj_t *plus = make_label(tank_card, LV_SYMBOL_PLUS, &lv_font_montserrat_14, t.accent);
    lv_obj_align(plus, LV_ALIGN_TOP_RIGHT, -8, 4);
    instant_.create(screen_, t, COL_X, RING_Y + TILE_H + 4, COL_W, TILE_H, "INSTANTANEO", &lv_font_montserrat_18, true);

    // ---- Bottom strip ---------------------------------------------------------
    trip_.create(screen_, t, 6 + 0 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "VIAGEM", &lv_font_montserrat_16, false);
    per100_.create(screen_, t, 6 + 1 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "L/100 KM", &lv_font_montserrat_16, false);
    range_.create(screen_, t, 6 + 2 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "AUTONOMIA", &lv_font_montserrat_16, false);
    engine_time_.create(screen_, t, 6 + 3 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "MOTOR", &lv_font_montserrat_16, false);

    for (GaugeTile *tile : { &consumed_, &instant_, &trip_, &per100_, &range_, &engine_time_ })
        tile->set_unavailable("--", t.muted);

    instant_kml_ = NAN;
    average_kml_ = NAN;
    set_rating(Rating::NO_DATA);
    DBG_LOGI(TAG, "Fuel screen created");
}

void FuelScreen::set_rating(Rating rating)
{
    if (rating == rating_ || !rating_pill_)
        return;
    rating_ = rating;
    const Theme &t = theme_manager_.get_theme();
    const char *text = "SEM DADOS";
    uint32_t bg = t.surface_alt, fg = t.text_secondary;
    switch (rating)
    {
        case Rating::NO_DATA: text = "SEM DADOS";    bg = t.surface_alt; fg = t.text_secondary; break;
        case Rating::STOPPED: text = "PARADO";       bg = t.surface_alt; fg = t.text_secondary; break;
        case Rating::ECO:     text = "ECONOMICO";    bg = t.success;     fg = t.bg; break;
        case Rating::NORMAL:  text = "NORMAL";       bg = t.accent;      fg = t.bg; break;
        case Rating::HIGH:    text = "ALTO CONSUMO"; bg = t.warning;     fg = t.bg; break;
        default: break;
    }
    lv_label_set_text(rating_pill_, text);
    lv_obj_set_style_bg_color(rating_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(rating_pill_, lv_color_hex(fg), 0);
    lv_obj_align(rating_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void FuelScreen::update(uint16_t autonomy, float fuel_used_liters, float average_consumption, float instant_consumption,
    float tank_capacity_liters, float trip_distance, float injector_pulse_ms, uint32_t engine_running_seconds)
{
    (void)autonomy;          // computed here from the tank estimate (set_tank)
    (void)injector_pulse_ms; // shown on the dashboard; this slot is AUTONOMIA
    if (screen_ == nullptr)
        return;

    // Call from the LVGL task or inside lvgl_port_lock().
    const Theme &t = theme_manager_.get_theme();
    char text[32];

    // ---- Average (ring centre + marker) ------------------------------------
    average_kml_ = valid(average_consumption, 0.0f, 99.9f) ? average_consumption : NAN;
    if (std::isfinite(average_kml_))
    {
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(average_kml_));
        set_text(average_label_, text);
        lv_obj_set_style_text_color(average_label_, lv_color_hex(t.primary), 0);

        const float clamped = std::min(average_kml_, RING_MAX_KML);
        const int32_t angle = static_cast<int32_t>(std::lround(clamped / RING_MAX_KML * RING_SWEEP));
        if (angle != marker_angle_)
        {
            // 4-degree tick centred on the average, kept inside the sweep.
            const int32_t a = std::clamp<int32_t>(angle, 2, RING_SWEEP - 2);
            lv_arc_set_bg_angles(average_marker_, a - 2, a + 2);
            lv_obj_remove_flag(average_marker_, LV_OBJ_FLAG_HIDDEN);
            marker_angle_ = angle;
        }
    }
    else
    {
        set_text(average_label_, "--.-");
        lv_obj_set_style_text_color(average_label_, lv_color_hex(t.muted), 0);
        if (marker_angle_ != -1000)
        {
            lv_obj_add_flag(average_marker_, LV_OBJ_FLAG_HIDDEN);
            marker_angle_ = -1000;
        }
    }

    // ---- Instant (ring arc) --------------------------------------------------
    instant_kml_ = valid(instant_consumption, 0.0f, 99.9f) ? instant_consumption : NAN;
    const int32_t steps = std::isfinite(instant_kml_)
        ? static_cast<int32_t>(std::lround(std::min(instant_kml_, RING_MAX_KML) / RING_MAX_KML * RING_STEPS))
        : 0;
    if (lv_arc_get_value(ring_) != steps)
        lv_arc_set_value(ring_, steps);
    const uint32_t ring_color = std::isfinite(instant_kml_) ? kml_color(t, instant_kml_) : t.muted;
    if (ring_color != ring_color_)
    {
        lv_obj_set_style_arc_color(ring_, lv_color_hex(ring_color), LV_PART_INDICATOR);
        ring_color_ = ring_color;
    }

    // ---- Driving rating: instant vs. this trip's average ---------------------
    if (!std::isfinite(instant_kml_))
        set_rating(std::isfinite(average_kml_) ? Rating::STOPPED : Rating::NO_DATA);
    else if (std::isfinite(average_kml_) && average_kml_ > 0.1f)
        set_rating(instant_kml_ >= average_kml_ * 1.10f ? Rating::ECO
                 : instant_kml_ < average_kml_ * 0.75f ? Rating::HIGH : Rating::NORMAL);
    else
        set_rating(instant_kml_ >= GOOD_KML ? Rating::ECO : instant_kml_ < POOR_KML ? Rating::HIGH : Rating::NORMAL);

    // ---- Tank level, or fuel consumed until a refuel is registered ----------
    render_tank(fuel_used_liters, tank_capacity_liters);

    // ---- Bottom strip ----------------------------------------------------------
    if (valid(trip_distance, 0.0f, 9999.9f))
    {
        std::snprintf(text, sizeof(text), trip_distance < 100.0f ? "%.1f km" : "%.0f km", static_cast<double>(trip_distance));
        trip_.set_value(text, t.primary);
    }
    else trip_.set_unavailable("--", t.muted);

    if (std::isfinite(average_kml_) && average_kml_ > 0.5f)
    {
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(100.0f / average_kml_));
        per100_.set_value(text, kml_color(t, average_kml_));
    }
    else per100_.set_unavailable("--", t.muted);

    render_range(tank_capacity_liters, trip_distance);

    format_duration(text, sizeof(text), engine_running_seconds);
    engine_time_.set_value(text, engine_running_seconds ? t.primary : t.muted);
}

void FuelScreen::render_tank(float fuel_used_liters, float tank_capacity_liters)
{
    const Theme &t = theme_manager_.get_theme();
    char text[32];
    if (tank_.level_known && valid(tank_capacity_liters, 1.0f, 200.0f))
    {
        const float level = std::clamp(tank_.level_l, 0.0f, tank_capacity_liters);
        const float share = level / tank_capacity_liters;
        const int pct = std::clamp(static_cast<int>(std::lround(share * 100.0f)), 0, 100);
        const uint32_t c = pct <= 15 ? t.error : pct <= 25 ? t.warning : t.accent;
        std::snprintf(text, sizeof(text), "%.1f L", static_cast<double>(level));
        consumed_.set_value(text, pct <= 15 ? t.error : t.primary);
        consumed_.set_level(share, c);
        char caption[24];
        std::snprintf(caption, sizeof(caption), "TANQUE  %d%%", pct);
        consumed_.set_caption(caption);
        return;
    }

    // Level unknown: this trip's consumption as a share of the tank.
    if (valid(fuel_used_liters, 0.0f, 999.9f))
    {
        std::snprintf(text, sizeof(text), fuel_used_liters < 10.0f ? "%.2f L" : "%.1f L", static_cast<double>(fuel_used_liters));
        if (valid(tank_capacity_liters, 1.0f, 200.0f))
        {
            const float share = fuel_used_liters / tank_capacity_liters;
            const int pct = std::clamp(static_cast<int>(std::lround(share * 100.0f)), 0, 100);
            const uint32_t c = pct >= 80 ? t.error : pct >= 60 ? t.warning : t.accent;
            consumed_.set_value(text, pct >= 80 ? t.error : t.primary);
            consumed_.set_level(share, c);
            char caption[32];
            std::snprintf(caption, sizeof(caption), "CONSUMIDO  %d%%", pct);
            consumed_.set_caption(caption);
        }
        else
        {
            consumed_.set_value(text, t.primary);
            consumed_.set_level(-1.0f, t.muted);
            consumed_.set_caption("CONSUMIDO");
        }
    }
    else
    {
        consumed_.set_unavailable("--", t.muted);
        consumed_.set_caption("CONSUMIDO");
    }
}

// Range = estimated litres left x the best km/l available:
//   1. the last full-to-full figure (measured at the pump);
//   2. this trip's average, once the trip is long enough to be stable;
//   3. the rated city consumption (spec sheet, conservative vs highway).
void FuelScreen::render_range(float tank_capacity_liters, float trip_distance_km)
{
    constexpr float MIN_TRIP_FOR_AVERAGE_KM = 10.0f;
    const Theme &t = theme_manager_.get_theme();
    const bool trip_average_ok = valid(average_kml_, 1.0f, 50.0f) &&
                                 valid(trip_distance_km, MIN_TRIP_FOR_AVERAGE_KM, 99999.0f);
    const float kml = valid(tank_.last_real_kml, 1.0f, 50.0f) ? tank_.last_real_kml
                    : trip_average_ok                        ? average_kml_
                                                             : FuelProfile::RATED_CITY_KML;
    if (!tank_.level_known || !std::isfinite(kml) || !valid(tank_capacity_liters, 1.0f, 200.0f))
    {
        range_.set_unavailable("--", t.muted);
        return;
    }
    const float km = std::clamp(tank_.level_l, 0.0f, tank_capacity_liters) * kml;
    char text[16];
    std::snprintf(text, sizeof(text), "%.0f km", static_cast<double>(km));
    range_.set_value(text, km < 30.0f ? t.error : km < 80.0f ? t.warning : t.primary);
}

void FuelScreen::on_tank_clicked(lv_event_t *event)
{
    auto *self = static_cast<FuelScreen *>(lv_event_get_user_data(event));
    // screen_ is null when this touch was a swipe that already left the page.
    if (!self || !self->screen_ || self->refuel_.is_open() || !self->refuel_callback_)
        return;
    self->refuel_.open(self->screen_, self->theme_manager_.get_theme(), self->tank_,
                       self->refuel_callback_, self->refuel_context_);
}

void FuelScreen::set_fuel_rate(float liters_per_hour)
{
    if (screen_ == nullptr)
        return;
    render_instant(liters_per_hour);
}

void FuelScreen::render_instant(float lph)
{
    const Theme &t = theme_manager_.get_theme();
    char text[24];
    if (std::isfinite(instant_kml_))
    {
        // Moving: km/l, bar against the ring's full scale.
        std::snprintf(text, sizeof(text), "%.1f km/l", static_cast<double>(instant_kml_));
        instant_.set_caption("INSTANTANEO");
        instant_.set_value(text, t.primary);
        instant_.set_level(instant_kml_ / RING_MAX_KML, kml_color(t, instant_kml_));
    }
    else if (valid(lph, 0.0f, 99.9f))
    {
        // Stopped / idling: km/l is undefined, show the flow instead.
        std::snprintf(text, sizeof(text), "%.2f L/h", static_cast<double>(lph));
        instant_.set_caption("VAZAO (PARADO)");
        instant_.set_value(text, t.primary);
        instant_.set_level(lph / 10.0f, lph > 3.0f ? t.warning : t.info);
    }
    else
    {
        instant_.set_caption("INSTANTANEO");
        instant_.set_unavailable("--", t.muted);
    }
}

void FuelScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_); // may be inside one of its own events
    screen_ = ring_ = average_marker_ = average_label_ = average_unit_ = rating_pill_ = nullptr;
    consumed_ = instant_ = trip_ = per100_ = range_ = engine_time_ = GaugeTile { };
    refuel_.forget(); // deleted with the screen
    ring_color_ = 0xFFFFFFFF;
    marker_angle_ = -1000;
    rating_ = Rating::NONE;
}
