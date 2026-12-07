#include "engine_screen.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "ENGINE_SCREEN";

namespace {
constexpr lv_coord_t RING_SIZE = 150;
constexpr lv_coord_t RING_X = 8;
constexpr lv_coord_t RING_Y = 26;
constexpr lv_coord_t RING_WIDTH = 10;
constexpr float ADV_MIN = -10.0f; // degrees BTDC, ring scale
constexpr float ADV_MAX = 50.0f;
constexpr int32_t ADV_STEPS = 600; // 0.1 degree resolution
constexpr lv_coord_t COL_X = 166;
constexpr lv_coord_t COL_W = 320 - 6 - COL_X;
constexpr lv_coord_t TILE_H = 74;
constexpr lv_coord_t STRIP_Y = 182;
constexpr lv_coord_t STRIP_H = 52;
constexpr lv_coord_t STRIP_W = 74;
constexpr lv_coord_t STRIP_GAP = 4;
// Trim deviation that fills the balance bar; colour thresholds below it.
constexpr int TRIM_FULL = 40, TRIM_WARN = 20, TRIM_ALERT = 30;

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
} // namespace

void EngineScreen::create()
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

    status_pill_ = make_label(screen_, "OFFLINE", &lv_font_montserrat_10, t.bg);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *section = make_label(screen_, "ENGINE / LIVE", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_align(section, LV_ALIGN_TOP_RIGHT, -9, 6);

    // ---- Ignition advance ring --------------------------------------------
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
    lv_arc_set_range(ring_, 0, ADV_STEPS);
    lv_arc_set_value(ring_, 0);

    lv_obj_t *caption = make_label(screen_, "AVANCO", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_style_text_letter_space(caption, 2, 0);
    lv_obj_align_to(caption, ring_, LV_ALIGN_CENTER, 0, -30);

    advance_label_ = make_label(screen_, "--.-", &lv_font_montserrat_42, t.muted);
    lv_obj_set_width(advance_label_, 120);
    lv_obj_set_style_text_align(advance_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(advance_label_, ring_, LV_ALIGN_CENTER, 0, -4);

    lv_obj_t *unit = make_label(screen_, "graus APMS", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align_to(unit, ring_, LV_ALIGN_CENTER, 0, 24);

    lv_obj_t *lo = make_label(screen_, "-10", &lv_font_montserrat_10, t.muted);
    lv_obj_align_to(lo, ring_, LV_ALIGN_BOTTOM_LEFT, 22, -12);
    lv_obj_t *hi = make_label(screen_, "50", &lv_font_montserrat_10, t.muted);
    lv_obj_align_to(hi, ring_, LV_ALIGN_BOTTOM_RIGHT, -22, -12);

    // ---- Fuel trims (centre-zero) -----------------------------------------
    // O2 integrator: short-term closed-loop correction from the lambda sensor.
    // BLM: long-term learned correction. Both 128 = neutral.
    integrator_.create(screen_, t, COL_X, RING_Y, COL_W, TILE_H, "INTEG. O2 (CURTO)", &lv_font_montserrat_18, true);
    integrator_.make_balance();
    blm_.create(screen_, t, COL_X, RING_Y + TILE_H + 4, COL_W, TILE_H, "BLM (LONGO)", &lv_font_montserrat_18, true);
    blm_.make_balance();

    // ---- Bottom strip -----------------------------------------------------
    iac_.create(screen_, t, 6 + 0 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "M. LENTA", &lv_font_montserrat_16, false);
    baro_.create(screen_, t, 6 + 1 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "PRESSAO", &lv_font_montserrat_16, false);
    air_.create(screen_, t, 6 + 2 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "AR ADM.", &lv_font_montserrat_16, false);
    ecu_.create(screen_, t, 6 + 3 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "ECU", &lv_font_montserrat_16, false);

    for (GaugeTile *tile : { &integrator_, &blm_, &iac_, &baro_, &air_, &ecu_ })
        tile->set_unavailable("--", t.muted);
    integrator_.set_balance(NAN, t.muted);
    blm_.set_balance(NAN, t.muted);
    set_status(Status::OFFLINE);
    DBG_LOGI(TAG, "Engine screen created");
}

bool EngineScreen::same(const EngineData &a, const EngineData &b)
{
    // NaN != NaN, so treat two invalid values as equal.
    auto eq = [](float x, float y) {
        return (x == y) || (!__builtin_isfinite(x) && !__builtin_isfinite(y));
    };
    return eq(a.ignition_advance_deg, b.ignition_advance_deg) &&
           eq(a.o2_integrator, b.o2_integrator) && eq(a.blm, b.blm) &&
           eq(a.iac_steps, b.iac_steps) && eq(a.baro_kpa, b.baro_kpa) &&
           eq(a.intake_temp_c, b.intake_temp_c) &&
           a.ecu_online == b.ecu_online && a.telemetry_fresh == b.telemetry_fresh &&
           a.engine_running == b.engine_running;
}

void EngineScreen::set_status(Status status)
{
    if (status == status_ || !status_pill_) return;
    status_ = status;
    const Theme &t = theme_.get_theme();
    const char *text = "OFF";
    uint32_t bg = t.error, fg = t.bg;
    switch (status)
    {
        case Status::OFFLINE: text = "OFFLINE";   bg = t.error;       fg = t.bg; break;
        case Status::NO_DATA: text = "SEM DADOS"; bg = t.warning;     fg = t.bg; break;
        case Status::STOPPED: text = "PARADO";    bg = t.surface_alt; fg = t.text_secondary; break;
        case Status::RUNNING: text = "MOTOR ON";  bg = t.success;     fg = t.bg; break;
        default: break;
    }
    lv_label_set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void EngineScreen::update(const EngineData &data)
{
    if (!screen_) return;
    if (has_last_ && same(data, last_)) return;
    last_ = data;
    has_last_ = true;

    const Theme &t = theme_.get_theme();
    char b[32];
    const bool ready = data.ecu_online && data.telemetry_fresh;

    set_status(!data.ecu_online ? Status::OFFLINE : !ready ? Status::NO_DATA
             : data.engine_running ? Status::RUNNING : Status::STOPPED);

    // ---- Advance ring ------------------------------------------------------
    if (valid(data.ignition_advance_deg, -90.0f, 90.0f))
    {
        const float adv = data.ignition_advance_deg;
        std::snprintf(b, sizeof(b), "%.1f", static_cast<double>(adv));
        set_text(advance_label_, b);
        lv_obj_set_style_text_color(advance_label_, lv_color_hex(t.primary), 0);
        const float clamped = adv < ADV_MIN ? ADV_MIN : adv > ADV_MAX ? ADV_MAX : adv;
        const int32_t steps = static_cast<int32_t>(std::lround((clamped - ADV_MIN) / (ADV_MAX - ADV_MIN) * ADV_STEPS));
        if (lv_arc_get_value(ring_) != steps) lv_arc_set_value(ring_, steps);
        // Retarded timing (< 0) usually means knock control or a fault.
        const uint32_t c = adv < 0.0f ? t.warning : t.accent;
        if (c != ring_color_) { lv_obj_set_style_arc_color(ring_, lv_color_hex(c), LV_PART_INDICATOR); ring_color_ = c; }
    }
    else
    {
        set_text(advance_label_, "--.-");
        lv_obj_set_style_text_color(advance_label_, lv_color_hex(t.muted), 0);
        if (lv_arc_get_value(ring_) != 0) lv_arc_set_value(ring_, 0);
    }

    // ---- Trims: raw value + signed deviation, centre-zero bar ---------------
    auto trim = [&](GaugeTile &tile, float value) {
        if (!valid(value, 0.0f, 255.0f)) {
            tile.set_unavailable("--", t.muted);
            tile.set_balance(NAN, t.muted);
            return;
        }
        const int raw = static_cast<int>(value);
        const int delta = raw - 128;
        const int mag = delta < 0 ? -delta : delta;
        const uint32_t c = mag >= TRIM_ALERT ? t.error : mag >= TRIM_WARN ? t.warning : t.success;
        std::snprintf(b, sizeof(b), "%+d  (%d)", delta, raw);
        tile.set_value(b, mag >= TRIM_WARN ? c : t.primary);
        tile.set_balance(static_cast<float>(delta) / TRIM_FULL, c);
    };
    trim(integrator_, data.o2_integrator);
    trim(blm_, data.blm);

    // ---- Bottom strip -------------------------------------------------------
    if (valid(data.iac_steps, 0.0f, 255.0f))
    {
        std::snprintf(b, sizeof(b), "%.0f p", static_cast<double>(data.iac_steps));
        iac_.set_value(b, t.primary);
    }
    else iac_.set_unavailable("--", t.muted);

    if (valid(data.baro_kpa, 50.0f, 120.0f))
    {
        std::snprintf(b, sizeof(b), "%.0f kPa", static_cast<double>(data.baro_kpa));
        baro_.set_value(b, t.primary);
    }
    else baro_.set_unavailable("--", t.muted);

    if (valid(data.intake_temp_c, -40.0f, 150.0f))
    {
        std::snprintf(b, sizeof(b), "%.0f\xC2\xB0" "C", static_cast<double>(data.intake_temp_c));
        air_.set_value(b, data.intake_temp_c >= 60.0f ? t.warning : t.primary);
    }
    else air_.set_unavailable("--", t.muted);

    ecu_.set_value(ready ? "ONLINE" : data.ecu_online ? "S/ DADOS" : "OFFLINE",
                   ready ? t.success : data.ecu_online ? t.warning : t.error);
}

void EngineScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = ring_ = advance_label_ = status_pill_ = nullptr;
    integrator_ = blm_ = iac_ = baro_ = air_ = ecu_ = GaugeTile { };
    ring_color_ = 0xFFFFFFFF;
    status_ = Status::NONE;
    has_last_ = false;
}
