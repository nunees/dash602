#include "dashboard_screen.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "sdcard.hpp"
#include "debug_log.hpp"

static const char *TAG = "DASHBOARD_SCREEN";

namespace {
constexpr lv_coord_t SCREEN_WIDTH = 320;
constexpr lv_coord_t SCREEN_HEIGHT = 240;

// Gauge geometry: 156 px arc centred at (160, 100).
constexpr lv_coord_t GAUGE_SIZE = 156;
constexpr lv_coord_t GAUGE_X = (SCREEN_WIDTH - GAUGE_SIZE) / 2;
constexpr lv_coord_t GAUGE_Y = 22;
constexpr lv_coord_t ARC_WIDTH = 10;
constexpr int32_t ARC_ROTATION = 135; // 0 rpm at bottom-left
constexpr int32_t ARC_SWEEP = 270;

constexpr uint16_t MAX_RPM = DashboardLimits::MAX_RPM;
constexpr uint16_t WARN_RPM = DashboardLimits::WARN_RPM;
constexpr uint16_t REDLINE_RPM = DashboardLimits::SHIFT_RPM;
constexpr uint16_t RUNNING_RPM = DashboardLimits::RUNNING_RPM;

// Side tiles 74 px wide; bottom strip of four tiles.
constexpr lv_coord_t SIDE_W = 74;
constexpr lv_coord_t SIDE_H = 74;
constexpr lv_coord_t LEFT_X = 6;
constexpr lv_coord_t RIGHT_X = SCREEN_WIDTH - 6 - SIDE_W;
constexpr lv_coord_t TOP_Y = 24;
constexpr lv_coord_t MID_Y = TOP_Y + SIDE_H + 4;
constexpr lv_coord_t STRIP_Y = 182;
constexpr lv_coord_t STRIP_H = 52;

bool in_range(float value, float lo, float hi) { return std::isfinite(value) && value >= lo && value <= hi; }
float ratio(float v, float lo, float hi) { return (v - lo) / (hi - lo); }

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

// A non-interactive arc: no knob, not clickable, flat ends on the track.
lv_obj_t *make_arc(lv_obj_t *parent, lv_coord_t width, uint32_t track, uint32_t indicator)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, GAUGE_SIZE, GAUGE_SIZE);
    lv_obj_set_pos(arc, GAUGE_X, GAUGE_Y);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(arc, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_pad_all(arc, 0, 0);
    lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(track), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(indicator), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, false, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, ARC_ROTATION);
    lv_arc_set_bg_angles(arc, 0, ARC_SWEEP);
    return arc;
}

int32_t rpm_to_angle(uint32_t rpm) { return static_cast<int32_t>(rpm) * ARC_SWEEP / MAX_RPM; }
} // namespace

void DashboardScreen::create()
{
    if (screen_ != nullptr)
    {
        ESP_LOGW(TAG, "Dashboard already created");
        return;
    }

    const Theme &t = theme_manager_.get_theme();
    DBG_LOGI(TAG, "Creating dashboard (%dx%d)", SCREEN_WIDTH, SCREEN_HEIGHT);

    screen_ = lv_obj_create(nullptr);
    lv_obj_set_size(screen_, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen_, 0, 0);
    lv_obj_set_style_pad_all(screen_, 0, 0);
    lv_obj_set_style_radius(screen_, 0, 0);
    lv_obj_remove_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);

    // ---- Status bar ------------------------------------------------------
    // Fan / pump / check-engine icons sit at the top-left (HeaderStatus on
    // the top layer, shared by all screens); keep x < 84 free here.

    status_pill_ = make_label(screen_, "SEM SINAL", &lv_font_montserrat_10, t.bg);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    link_icon_ = make_label(screen_, LV_SYMBOL_WIFI, &lv_font_montserrat_14, t.error);
    lv_obj_align(link_icon_, LV_ALIGN_TOP_RIGHT, -9, 3);
    const bool sd_present = SDCard::present_;
    lv_obj_t *sd_icon = make_label(screen_, LV_SYMBOL_SD_CARD, &lv_font_montserrat_14, sd_present ? t.success : t.muted);
    lv_obj_align_to(sd_icon, link_icon_, LV_ALIGN_OUT_LEFT_MID, -8, 0);

    // ---- Centre gauge ----------------------------------------------------
    build_gauge(t);

    // ---- Side tiles ------------------------------------------------------
    coolant_.create(screen_, t, LEFT_X, TOP_Y, SIDE_W, SIDE_H, "AGUA", &lv_font_montserrat_18, true);
    battery_.create(screen_, t, LEFT_X, MID_Y, SIDE_W, SIDE_H, "BATERIA", &lv_font_montserrat_18, true);
    throttle_.create(screen_, t, RIGHT_X, TOP_Y, SIDE_W, SIDE_H, "TPS", &lv_font_montserrat_18, true);
    intake_.create(screen_, t, RIGHT_X, MID_Y, SIDE_W, SIDE_H, "AR ADM.", &lv_font_montserrat_18, true);

    // ---- Bottom strip ----------------------------------------------------
    constexpr lv_coord_t STRIP_W = 74;
    constexpr lv_coord_t STRIP_GAP = 4;
    map_.create(screen_, t, LEFT_X + 0 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "MAP (kPa)", &lv_font_montserrat_16, false);
    injection_.create(screen_, t, LEFT_X + 1 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "INJ. (MS)", &lv_font_montserrat_16, false);
    oxygen_.create(screen_, t, LEFT_X + 2 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "SONDA", &lv_font_montserrat_16, false);
    consumption_.create(screen_, t, LEFT_X + 3 * (STRIP_W + STRIP_GAP), STRIP_Y, STRIP_W, STRIP_H, "C. L/h", &lv_font_montserrat_16, false);

    // Created last so it draws over the strip it covers.
    build_ecu_alert(t);

    show_offline();
    DBG_LOGI(TAG, "Dashboard created (SD %s)", sd_present ? "present" : "absent");
    // ScreenManager owns screen navigation; do not load the screen here.
}

void DashboardScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = rpm_arc_ = speed_label_ = speed_unit_ = rpm_label_ = status_pill_ = link_icon_ = ecu_alert_ = nullptr;
    target_arc_ = target_label_ = nullptr;
    target_rpm_ = 0xFFFF;
    coolant_ = battery_ = throttle_ = intake_ = map_ = injection_ = oxygen_ = consumption_ = GaugeTile { };
    online_ = false;
    has_online_state_ = false;
    speed_kmh_ = 0;
    rpm_ = 0;
    arc_color_ = 0xFFFFFFFF;
    status_ = Status::NONE;
}

void DashboardScreen::build_gauge(const Theme &t)
{
    // Track + live indicator.
    rpm_arc_ = make_arc(screen_, ARC_WIDTH, t.surface_alt, t.accent);
    lv_arc_set_range(rpm_arc_, 0, MAX_RPM);
    lv_arc_set_value(rpm_arc_, 0);
    arc_color_ = t.accent;

    // Thin redline stripe on the outer edge from REDLINE_RPM to the end.
    lv_obj_t *redline = make_arc(screen_, 3, t.error, t.error);
    lv_arc_set_bg_angles(redline, rpm_to_angle(REDLINE_RPM), ARC_SWEEP);
    lv_obj_set_style_arc_opa(redline, LV_OPA_TRANSP, LV_PART_INDICATOR);

    // Tick numbers 0..7 (x1000 rpm) just inside the ring.
    const float cx = GAUGE_X + GAUGE_SIZE / 2.0f;
    const float cy = GAUGE_Y + GAUGE_SIZE / 2.0f;
    const float r = GAUGE_SIZE / 2.0f - ARC_WIDTH - 9.0f;
    for (uint32_t k = 0; k <= MAX_RPM / 1000; ++k)
    {
        const float deg = static_cast<float>(ARC_ROTATION + rpm_to_angle(k * 1000));
        const float rad = deg * static_cast<float>(M_PI) / 180.0f;
        char text[4];
        std::snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(k));
        lv_obj_t *tick = make_label(screen_, text, &lv_font_montserrat_10,
                                    k * 1000 >= REDLINE_RPM ? t.error : t.muted);
        // Centre each label on its point (labels are about 6x12 px).
        lv_obj_set_pos(tick, static_cast<lv_coord_t>(std::lround(cx + r * std::cos(rad) - 3.0f)),
                       static_cast<lv_coord_t>(std::lround(cy + r * std::sin(rad) - 6.0f)));
    }

    speed_label_ = make_label(screen_, "--", &lv_font_montserrat_42, t.primary);
    lv_obj_set_width(speed_label_, 100);
    lv_obj_set_style_text_align(speed_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(speed_label_, rpm_arc_, LV_ALIGN_CENTER, 0, -8);

    speed_unit_ = make_label(screen_, "km/h", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align_to(speed_unit_, rpm_arc_, LV_ALIGN_CENTER, 0, 22);

    rpm_label_ = make_label(screen_, "-- rpm", &lv_font_montserrat_14, t.muted);
    lv_obj_set_width(rpm_label_, 90);
    lv_obj_set_style_text_align(rpm_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(rpm_label_, rpm_arc_, LV_ALIGN_CENTER, 0, 58);

    // Desired idle RPM: a short stripe across the ring (drawn over the
    // indicator) and a caption under the rpm readout. Hidden until known.
    target_arc_ = make_arc(screen_, ARC_WIDTH, t.info, t.info);
    lv_obj_set_style_arc_opa(target_arc_, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_add_flag(target_arc_, LV_OBJ_FLAG_HIDDEN);

    target_label_ = make_label(screen_, "", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_width(target_label_, 90);
    lv_obj_set_style_text_align(target_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(target_label_, rpm_arc_, LV_ALIGN_CENTER, 0, 74);
}

// 0 = unknown (engine stopped or bench ECU): marker and caption hidden.
void DashboardScreen::set_target(uint16_t desired_rpm)
{
    if (desired_rpm == target_rpm_ || !target_arc_)
        return;
    target_rpm_ = desired_rpm;
    if (desired_rpm == 0 || desired_rpm > MAX_RPM)
    {
        lv_obj_add_flag(target_arc_, LV_OBJ_FLAG_HIDDEN);
        set_text(target_label_, "");
        return;
    }
    const int32_t angle = rpm_to_angle(desired_rpm);
    lv_arc_set_bg_angles(target_arc_, angle > 1 ? angle - 1 : 0, angle + 2);
    lv_obj_remove_flag(target_arc_, LV_OBJ_FLAG_HIDDEN);
    char text[24];
    std::snprintf(text, sizeof(text), "alvo %u rpm", static_cast<unsigned>(desired_rpm));
    set_text(target_label_, text);
}

// Covers the bottom strip, whose tiles only show "--" while offline.
void DashboardScreen::build_ecu_alert(const Theme &t)
{
    ecu_alert_ = lv_obj_create(screen_);
    lv_obj_set_pos(ecu_alert_, LEFT_X, STRIP_Y);
    lv_obj_set_size(ecu_alert_, SCREEN_WIDTH - 2 * LEFT_X, STRIP_H);
    lv_obj_set_style_bg_color(ecu_alert_, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(ecu_alert_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ecu_alert_, lv_color_hex(t.error), 0);
    lv_obj_set_style_border_width(ecu_alert_, 2, 0);
    lv_obj_set_style_radius(ecu_alert_, 10, 0);
    lv_obj_set_style_pad_all(ecu_alert_, 0, 0);
    lv_obj_set_style_shadow_width(ecu_alert_, 0, 0);
    lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_CLICKABLE); // swipes pass through
    lv_obj_add_flag(ecu_alert_, LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_obj_t *title = make_label(ecu_alert_, LV_SYMBOL_WARNING "  ECU NAO ENCONTRADA", &lv_font_montserrat_16, t.error);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 7);

    lv_obj_t *detail = make_label(ecu_alert_, "Aguardando dados do veiculo...", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_MID, 0, -7);

    lv_obj_add_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
}

void DashboardScreen::set_ecu_alert(bool visible)
{
    if (!ecu_alert_)
        return;
    if (visible)
        lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
}

void DashboardScreen::set_status(Status status)
{
    if (status == status_ || !status_pill_)
        return;
    status_ = status;
    const Theme &t = theme_manager_.get_theme();
    const char *text = "SEM SINAL";
    uint32_t bg = t.error;
    switch (status)
    {
        case Status::OFFLINE: text = "SEM SINAL"; bg = t.error; break;
        case Status::READY:   text = "PRONTO";    bg = t.surface_alt; break;
        case Status::RUNNING: text = "MOTOR ON";  bg = t.success; break;
        case Status::SHIFT:   text = "TROCAR";    bg = t.error; break;
        case Status::WARMUP:   text = "AQUECENDO <3000 RPM";    bg = t.info; break;
        case Status::COLD_REV: text = "MOTOR FRIO! ALIVIE";      bg = t.error; break;
        default: break;
    }
    lv_label_set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(status == Status::READY ? t.text_secondary : t.bg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4); // re-centre after width change
}

void DashboardScreen::show_offline()
{
    const Theme &t = theme_manager_.get_theme();
    set_status(Status::OFFLINE);
    lv_obj_set_style_text_color(link_icon_, lv_color_hex(t.error), 0);
    lv_arc_set_value(rpm_arc_, 0);
    set_text(speed_label_, "--");
    lv_obj_set_style_text_color(speed_label_, lv_color_hex(t.muted), 0);
    set_text(rpm_label_, "-- rpm");
    lv_obj_set_style_text_color(rpm_label_, lv_color_hex(t.muted), 0);
    set_target(0);
    coolant_.set_unavailable("--", t.muted);
    battery_.set_unavailable("--", t.muted);
    throttle_.set_unavailable("--", t.muted);
    intake_.set_unavailable("--", t.muted);
    map_.set_unavailable("--", t.muted);
    injection_.set_unavailable("--", t.muted);
    oxygen_.set_unavailable("--", t.muted);
    consumption_.set_unavailable("--", t.muted);
    set_ecu_alert(true);
    speed_kmh_ = 0;
    rpm_ = 0;
}

void DashboardScreen::set_online(bool online)
{
    if (!screen_ || (has_online_state_ && online == online_))
        return;
    has_online_state_ = true;
    online_ = online;
    const Theme &t = theme_manager_.get_theme();
    if (!online)
    {
        show_offline();
        return;
    }
    set_ecu_alert(false);
    lv_obj_set_style_text_color(link_icon_, lv_color_hex(t.success), 0);
    lv_obj_set_style_text_color(speed_label_, lv_color_hex(t.primary), 0);
}

void DashboardScreen::update(const EcuMeasurements &m)
{
    if (screen_ == nullptr)
        return;
    set_online(true);

    const Theme &t = theme_manager_.get_theme();
    char text[24];
    speed_kmh_ = m.speed;
    rpm_ = m.rpm;

    // ---- Gauge -----------------------------------------------------------
    const uint16_t rpm = m.rpm > MAX_RPM ? MAX_RPM : m.rpm;
    if (lv_arc_get_value(rpm_arc_) != rpm)
        lv_arc_set_value(rpm_arc_, rpm);
    const uint32_t rpm_color = m.rpm >= REDLINE_RPM ? t.error : m.rpm >= WARN_RPM ? t.warning : t.accent;
    if (rpm_color != arc_color_)
    {
        lv_obj_set_style_arc_color(rpm_arc_, lv_color_hex(rpm_color), LV_PART_INDICATOR);
        arc_color_ = rpm_color;
    }
    std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(m.speed));
    set_text(speed_label_, text);
    std::snprintf(text, sizeof(text), "%u rpm", static_cast<unsigned>(m.rpm));
    set_text(rpm_label_, text);
    lv_obj_set_style_text_color(rpm_label_, lv_color_hex(m.rpm >= WARN_RPM ? rpm_color : t.text_secondary), 0);
    set_target(m.desired_rpm);

    const bool cold = warmup_.update(m.coolant);
    Status status = Status::READY;
    if (m.rpm >= REDLINE_RPM) status = Status::SHIFT;
    else if (m.rpm >= RUNNING_RPM && cold)
        status = m.rpm >= WarmupTracker::COLD_RPM_LIMIT ? Status::COLD_REV : Status::WARMUP;
    else if (m.rpm >= RUNNING_RPM) status = Status::RUNNING;
    set_status(status);

    // ---- Coolant: cold < 60, normal, hot >= 105 ----------------------------
    if (in_range(m.coolant, -40.0f, 150.0f))
    {
        const uint32_t c = m.coolant < 60.0f ? t.cold : m.coolant >= 105.0f ? t.hot : t.success;
        std::snprintf(text, sizeof(text), "%.0f\xC2\xB0" "C", static_cast<double>(m.coolant));
        coolant_.set_value(text, m.coolant >= 105.0f ? t.hot : t.primary);
        coolant_.set_level(ratio(m.coolant, 40.0f, 120.0f), c);
    }
    else coolant_.set_unavailable("--", t.muted);

    // ---- Battery: expect charging voltage while the engine runs ------------
    if (in_range(m.battery_voltage, 0.0f, 25.0f))
    {
        const bool running = m.rpm >= RUNNING_RPM;
        const float v = m.battery_voltage;
        const uint32_t c = v < 12.0f || v > 15.0f ? t.error
                         : (running && v < 13.2f) || (!running && v < 12.4f) ? t.warning
                         : t.success;
        std::snprintf(text, sizeof(text), "%.1f V", static_cast<double>(v));
        battery_.set_value(text, c == t.success ? t.primary : c);
        battery_.set_level(ratio(v, 11.0f, 15.0f), c);
    }
    else battery_.set_unavailable("--", t.muted);

    // ---- Throttle -------------------------------------------------------------
    if (in_range(m.throttle, 0.0f, 100.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f%%", static_cast<double>(m.throttle));
        throttle_.set_value(text, t.primary);
        throttle_.set_level(m.throttle / 100.0f, m.throttle >= 90.0f ? t.warning : t.accent_secondary);
    }
    else throttle_.set_unavailable("--", t.muted);

    // ---- Intake air -----------------------------------------------------------
    if (in_range(m.air_temp, -40.0f, 120.0f))
    {
        const uint32_t c = m.air_temp < 10.0f ? t.cold : m.air_temp > 50.0f ? t.warning : t.info;
        std::snprintf(text, sizeof(text), "%.0f\xC2\xB0" "C", static_cast<double>(m.air_temp));
        intake_.set_value(text, m.air_temp > 50.0f ? t.warning : t.primary);
        intake_.set_level(ratio(m.air_temp, -10.0f, 70.0f), c);
    }
    else intake_.set_unavailable("--", t.muted);

    // ---- Bottom strip ------------------------------------------------------------
    if (in_range(m.map, 0.0f, 2.5f)) // decoder returns bar
    {
        std::snprintf(text, sizeof(text), "%.2f", static_cast<double>(m.map * 100.0f));
        map_.set_value(text, t.primary);
    }
    else map_.set_unavailable("--", t.muted);

    if (in_range(m.inject_ms, 0.0f, 50.0f))
    {
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(m.inject_ms));
        injection_.set_value(text, t.primary);
    }
    else injection_.set_unavailable("--", t.muted);

    // Narrowband O2: < 0.40 V lean, > 0.60 V rich; it should swing across.
    if (in_range(m.oxygen, 0.0f, 1.2f))
    {
        const uint32_t c = m.oxygen < 0.40f ? t.cold : m.oxygen > 0.60f ? t.hot : t.success;
        std::snprintf(text, sizeof(text), "%.3f", static_cast<double>(m.oxygen));
        oxygen_.set_value(text, c);
    }
    else oxygen_.set_unavailable("--", t.muted);
}

void DashboardScreen::set_consumption(float instant_kml, float fuel_lph)
{
    if (!screen_ || !online_)
        return;
    const Theme &t = theme_manager_.get_theme();
    char text[24];
    // Stopped or crawling: km/l is meaningless, show the flow instead.
    if (speed_kmh_ >= 5 && in_range(instant_kml, 0.0f, 99.9f))
    {
        std::snprintf(text, sizeof(text), "%.1f km/l", static_cast<double>(instant_kml));
        consumption_.set_value(text, instant_kml >= 12.0f ? t.success : instant_kml < 6.0f ? t.warning : t.primary);
    }
    else if (in_range(fuel_lph, 0.0f, 99.9f))
    {
        std::snprintf(text, sizeof(text), "%.2f", static_cast<double>(fuel_lph));
        consumption_.set_value(text, t.primary);
    }
    else consumption_.set_unavailable("--", t.muted);
}

lv_obj_t *DashboardScreen::get_screen() const { return screen_; }
