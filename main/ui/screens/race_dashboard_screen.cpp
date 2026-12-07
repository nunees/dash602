#include "race_dashboard_screen.hpp"
#include "screen_ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "debug_log.hpp"

static constexpr const char *TAG = "RACE_DASHBOARD";

namespace {
using namespace DashboardLimits;

// Shift-light bar: 28 segments of 250 rpm.
constexpr lv_coord_t BAR_X = 7;
constexpr lv_coord_t BAR_Y = 30;
constexpr lv_coord_t BAR_H = 22;
constexpr lv_coord_t SEG_W = 9;
constexpr lv_coord_t SEG_GAP = 2;
constexpr uint16_t SEG_RPM = 250;

// Value grid: 4 x 2 cells, x 8..312.
constexpr std::size_t GRID_COLUMNS = 4;
constexpr lv_coord_t CELL_W = 73;
constexpr lv_coord_t CELL_GAP = 4;
constexpr lv_coord_t CELL_H = 44;   // two rows end at y 238
constexpr lv_coord_t GRID_Y = 146;

enum CellIndex : std::size_t { COOLANT, AIR, LAMBDA, OXYGEN, BATTERY, MAP, TPS, ADVANCE };

// Narrow-band O2 sensor: it only tells rich or lean of lambda 1 (it switches
// around 0.45 V), so the lambda cell shows that state, not a number.
constexpr float O2_LEAN_V = 0.30f;
constexpr float O2_RICH_V = 0.60f;

bool in_range(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(label, text);
}

// Colour of a lit segment by the rpm it stands for.
uint32_t segment_color(const Theme &t, std::size_t index)
{
    const auto rpm = static_cast<uint32_t>((index + 1) * SEG_RPM);
    return rpm <= 4500 ? t.success : rpm <= WARN_RPM ? t.attention : t.error;
}
} // namespace

// =========================================================
// Build / destroy
// =========================================================

void RaceDashboardScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    lv_obj_set_style_border_color(screen_, lv_color_hex(t.error), 0);
    lv_obj_set_style_border_width(screen_, 0, 0);

    // Top-left x < 84 belongs to the HeaderStatus icons.
    status_pill_ = CorsairUI::label(screen_, "SEM SINAL", &lv_font_montserrat_10, t.bg, 0, 0);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    build_bar(t);

    // ---- RPM and speed ------------------------------------------------------
    lv_obj_t *rpm_card = CorsairUI::card(screen_, t, 8, 70, 176, 72);
    CorsairUI::label(rpm_card, "RPM", &lv_font_montserrat_10, t.text_secondary, 8, 4);
    rpm_peak_ = CorsairUI::label(rpm_card, "", &lv_font_montserrat_10, t.muted, 70, 4, 98);
    lv_obj_set_style_text_align(rpm_peak_, LV_TEXT_ALIGN_RIGHT, 0);
    rpm_target_ = CorsairUI::label(rpm_card, "", &lv_font_montserrat_10, t.info, 34, 4, 60);
    rpm_value_ = CorsairUI::label(rpm_card, "----", &lv_font_montserrat_46, t.muted, 8, 18, 160);
    lv_obj_set_style_text_align(rpm_value_, LV_TEXT_ALIGN_RIGHT, 0);

    // Gear box at the left of the rpm digits (4 digits end ~x 52).
    gear_box_ = lv_obj_create(rpm_card);
    lv_obj_remove_style_all(gear_box_);
    lv_obj_set_pos(gear_box_, 6, 20);
    lv_obj_set_size(gear_box_, 38, 46);
    lv_obj_set_style_radius(gear_box_, 6, 0);
    lv_obj_set_style_bg_opa(gear_box_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(gear_box_, lv_color_hex(t.surface_alt), 0);
    lv_obj_remove_flag(gear_box_, LV_OBJ_FLAG_CLICKABLE);
    CorsairUI::gesture(gear_box_);
    gear_label_ = UiFactory::create_label(gear_box_, "-", &lv_font_montserrat_38, t.muted);
    lv_obj_add_flag(gear_label_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_center(gear_label_);
    shown_gear_ = 0xFF;

    lv_obj_t *speed_card = CorsairUI::card(screen_, t, 190, 70, 122, 72);
    CorsairUI::label(speed_card, "KM/H", &lv_font_montserrat_10, t.text_secondary, 8, 4);
    speed_peak_ = CorsairUI::label(speed_card, "", &lv_font_montserrat_10, t.muted, 44, 4, 70);
    lv_obj_set_style_text_align(speed_peak_, LV_TEXT_ALIGN_RIGHT, 0);
    speed_value_ = CorsairUI::label(speed_card, "---", &lv_font_montserrat_46, t.muted, 8, 18, 106);
    lv_obj_set_style_text_align(speed_value_, LV_TEXT_ALIGN_RIGHT, 0);

    // ---- Value grid -----------------------------------------------------------
    static const char *const CAPTIONS[CELLS] = {
        "MOTOR \xC2\xB0" "C", "AR \xC2\xB0" "C", "LAMBDA", "SONDA V",
        "BATERIA V", "MAP kPa", "TPS %", "AVANCO \xC2\xB0",
    };
    for (std::size_t i = 0; i < CELLS; ++i)
    {
        const int x = 8 + static_cast<int>(i % GRID_COLUMNS) * (CELL_W + CELL_GAP);
        const int y = GRID_Y + static_cast<int>(i / GRID_COLUMNS) * (CELL_H + 4);
        // The lambda state is a word (POBRE / IDEAL / RICA): smaller font to fit.
        build_cell(cells_[i], t, x, y, CAPTIONS[i], i == LAMBDA ? &lv_font_montserrat_18 : &lv_font_montserrat_28);
    }

    build_ecu_alert(t);

    flash_timer_ = lv_timer_create(on_flash, FLASH_MS, this);
    has_online_state_ = false;
    status_ = Status::NONE;
    lit_ = -1;
    show_offline();
    DBG_LOGI(TAG, "Race dashboard created");
}

void RaceDashboardScreen::build_bar(const Theme &t)
{
    for (std::size_t i = 0; i < SEGMENTS; ++i)
    {
        lv_obj_t *seg = lv_obj_create(screen_);
        lv_obj_remove_style_all(seg);
        lv_obj_set_pos(seg, BAR_X + static_cast<lv_coord_t>(i) * (SEG_W + SEG_GAP), BAR_Y);
        lv_obj_set_size(seg, SEG_W, BAR_H);
        lv_obj_set_style_radius(seg, 2, 0);
        lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(seg, lv_color_hex(t.surface_alt), 0);
        lv_obj_remove_flag(seg, LV_OBJ_FLAG_CLICKABLE);
        CorsairUI::gesture(seg);
        segments_[i] = seg;
    }
    // x1000 scale under the bar: one label every 4 segments.
    for (uint32_t k = 0; k <= MAX_RPM / 1000; ++k)
    {
        char text[4];
        std::snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(k));
        const int x = std::clamp<int>(static_cast<int>(BAR_X + static_cast<lv_coord_t>(k) * 4 * (SEG_W + SEG_GAP)) - 4, 2, 304);
        CorsairUI::label(screen_, text, &lv_font_montserrat_10, k * 1000 >= SHIFT_RPM ? t.error : t.muted,
                         x, BAR_Y + BAR_H + 2);
    }
}

void RaceDashboardScreen::build_cell(Cell &cell, const Theme &t, int x, int y, const char *caption, const lv_font_t *font)
{
    cell.box = CorsairUI::card(screen_, t, x, y, CELL_W, CELL_H);
    cell.caption = CorsairUI::label(cell.box, caption, &lv_font_montserrat_10, t.text_secondary, 5, 3, CELL_W - 10);
    // Montserrat 28 has ~6 px above the digits, so they clear the caption;
    // the 18 px word sits lower, centred in the space below it.
    const bool large = font == &lv_font_montserrat_28;
    cell.value = CorsairUI::label(cell.box, "--", font, t.muted, 5, large ? 10 : 19, CELL_W - 10);
    lv_obj_set_style_text_align(cell.value, LV_TEXT_ALIGN_RIGHT, 0);
    cell.level = Level::NORMAL;
    cell.styled = false;
}

// Over the value grid, which only shows "--" while offline.
void RaceDashboardScreen::build_ecu_alert(const Theme &t)
{
    ecu_alert_ = lv_obj_create(screen_);
    lv_obj_set_pos(ecu_alert_, 8, GRID_Y);
    lv_obj_set_size(ecu_alert_, 304, 2 * CELL_H + 4); // the whole grid
    lv_obj_set_style_bg_color(ecu_alert_, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(ecu_alert_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ecu_alert_, lv_color_hex(t.error), 0);
    lv_obj_set_style_border_width(ecu_alert_, 2, 0);
    lv_obj_set_style_radius(ecu_alert_, 10, 0);
    lv_obj_set_style_pad_all(ecu_alert_, 0, 0);
    lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_CLICKABLE);
    CorsairUI::gesture(ecu_alert_);
    lv_obj_t *title = UiFactory::create_label(ecu_alert_, LV_SYMBOL_WARNING "  ECU NAO ENCONTRADA", &lv_font_montserrat_18, t.error);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *detail = UiFactory::create_label(ecu_alert_, "Aguardando dados do veiculo...", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 14);
    lv_obj_add_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
}

void RaceDashboardScreen::destroy()
{
    if (!screen_)
        return;
    if (flash_timer_)
    {
        lv_timer_delete(flash_timer_);
        flash_timer_ = nullptr;
    }
    lv_obj_delete_async(screen_);
    screen_ = status_pill_ = rpm_value_ = rpm_peak_ = rpm_target_ = speed_value_ = speed_peak_ = ecu_alert_ = nullptr;
    gear_box_ = gear_label_ = nullptr;
    shown_gear_ = 0xFF;
    segments_ = { };
    cells_ = { };
    online_ = false;
    has_online_state_ = false;
    status_ = Status::NONE;
    lit_ = -1;
    shift_ = false;
    flash_on_ = false;
}

// =========================================================
// State
// =========================================================

void RaceDashboardScreen::set_status(Status status)
{
    if (status == status_ || !status_pill_)
        return;
    status_ = status;
    const Theme &t = theme_.get_theme();
    const char *text = "SEM SINAL";
    uint32_t bg = t.error, fg = t.bg;
    switch (status)
    {
        case Status::OFFLINE:  text = "SEM SINAL"; bg = t.error; break;
        case Status::READY:    text = "PRONTO"; bg = t.surface_alt; fg = t.text_secondary; break;
        case Status::RUNNING:  text = "MOTOR ON"; bg = t.success; break;
        case Status::SHIFT:    text = "TROCAR"; bg = t.error; break;
        case Status::WARMUP:   text = "AQUECENDO <3000 RPM"; bg = t.info; break;
        case Status::COLD_REV: text = "MOTOR FRIO! ALIVIE"; bg = t.error; break;
        default: break;
    }
    lv_label_set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void RaceDashboardScreen::set_cell(Cell &cell, const char *text, Level level)
{
    set_text(cell.value, text);
    if (cell.styled && cell.level == level)
        return;
    cell.level = level;
    cell.styled = true;
    const Theme &t = theme_.get_theme();
    // ALERT inverts the cell (red block), WARN frames it amber, the rest tint the digits.
    uint32_t bg = t.surface, border = t.surface_alt, value = t.primary, caption = t.text_secondary;
    lv_coord_t border_w = 1;
    switch (level)
    {
        case Level::ALERT: bg = t.error; border = t.error; value = t.bg; caption = t.bg; break;
        case Level::WARN:  border = t.attention; value = t.attention; border_w = 2; break;
        case Level::COLD:  value = t.cold; break;
        case Level::LEAN:  value = t.cold; break;
        case Level::RICH:  value = t.hot; break;
        case Level::IDEAL: value = t.success; break;
        case Level::NORMAL:
        default: break;
    }
    if (!online_)
        value = t.muted;
    lv_obj_set_style_bg_color(cell.box, lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(cell.box, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(cell.box, border_w, 0);
    lv_obj_set_style_text_color(cell.value, lv_color_hex(value), 0);
    lv_obj_set_style_text_color(cell.caption, lv_color_hex(caption), 0);
}

void RaceDashboardScreen::show_gear(uint8_t gear)
{
    if (!gear_label_ || gear == shown_gear_)
        return;
    shown_gear_ = gear;
    const Theme &t = theme_.get_theme();
    char text[4];
    if (gear >= 1 && gear <= GearEstimator::GEARS)
        std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(gear));
    else
        std::snprintf(text, sizeof(text), "-");
    lv_label_set_text(gear_label_, text);
    lv_obj_set_style_text_color(gear_label_, lv_color_hex(gear ? t.bg : t.muted), 0);
    lv_obj_set_style_bg_color(gear_box_, lv_color_hex(gear ? t.accent : t.surface_alt), 0);
    lv_obj_center(gear_label_);
}

void RaceDashboardScreen::paint_bar()
{
    if (!screen_)
        return;
    const Theme &t = theme_.get_theme();
    const int lit = online_ ? std::clamp(static_cast<int>(std::lround(rpm_ / static_cast<float>(SEG_RPM))), 0,
                                         static_cast<int>(SEGMENTS))
                            : 0;
    for (std::size_t i = 0; i < SEGMENTS; ++i)
    {
        uint32_t color = t.surface_alt;
        if (static_cast<int>(i) < lit)
            color = shift_ ? (flash_on_ ? t.error : t.surface_alt) : segment_color(t, i);
        lv_obj_set_style_bg_color(segments_[i], lv_color_hex(color), 0);
    }
    lit_ = lit;
    lv_obj_set_style_border_width(screen_, shift_ && flash_on_ ? 4 : 0, 0);
}

void RaceDashboardScreen::on_flash(lv_timer_t *timer)
{
    auto *self = static_cast<RaceDashboardScreen *>(lv_timer_get_user_data(timer));
    if (!self || !self->screen_ || !self->shift_)
        return;
    self->flash_on_ = !self->flash_on_;
    self->paint_bar();
}

void RaceDashboardScreen::show_offline()
{
    set_status(Status::OFFLINE);
    rpm_ = 0;
    shift_ = false;
    flash_on_ = false;
    paint_bar();
    const Theme &t = theme_.get_theme();
    set_text(rpm_value_, "----");
    lv_obj_set_style_text_color(rpm_value_, lv_color_hex(t.muted), 0);
    set_text(rpm_target_, "");
    set_text(speed_value_, "---");
    lv_obj_set_style_text_color(speed_value_, lv_color_hex(t.muted), 0);
    show_gear(0);
    last_update_tick_ = 0; // the next frame starts a fresh interval
    for (Cell &cell : cells_)
    {
        cell.styled = false;
        set_cell(cell, "--", Level::NORMAL);
    }
    if (ecu_alert_)
        lv_obj_remove_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
}

void RaceDashboardScreen::set_online(bool online)
{
    if (!screen_ || (has_online_state_ && online == online_))
        return;
    has_online_state_ = true;
    online_ = online;
    if (!online)
    {
        show_offline();
        return;
    }
    if (ecu_alert_)
        lv_obj_add_flag(ecu_alert_, LV_OBJ_FLAG_HIDDEN);
    for (Cell &cell : cells_)
        cell.styled = false; // repaint value colours for online
}

void RaceDashboardScreen::set_consumption(float instant_kml, float fuel_lph)
{
    // No consumption slot on this layout (see the Fuel page).
    (void)instant_kml;
    (void)fuel_lph;
}

// =========================================================
// Live update
// =========================================================

void RaceDashboardScreen::update(const EcuMeasurements &m)
{
    if (!screen_)
        return;
    set_online(true);
    const Theme &t = theme_.get_theme();
    char text[16];

    // ---- RPM, shift lights, status ------------------------------------------
    rpm_ = m.rpm;
    const bool was_shift = shift_;
    shift_ = m.rpm >= SHIFT_RPM;
    if (shift_ && !was_shift) flash_on_ = true;
    const int lit = std::clamp(static_cast<int>(std::lround(rpm_ / static_cast<float>(SEG_RPM))), 0,
                               static_cast<int>(SEGMENTS));
    if (lit != lit_ || shift_ != was_shift)
        paint_bar();

    std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(m.rpm));
    set_text(rpm_value_, text);
    lv_obj_set_style_text_color(rpm_value_, lv_color_hex(m.rpm >= SHIFT_RPM ? t.error : m.rpm >= WARN_RPM ? t.attention : t.primary), 0);
    if (m.desired_rpm > 0)
        std::snprintf(text, sizeof(text), "ALVO %u", static_cast<unsigned>(m.desired_rpm));
    else
        text[0] = '\0';
    set_text(rpm_target_, text);

    // Gear from speed / rpm; dt feeds the estimator's learning.
    const uint32_t now = lv_tick_get();
    const float dt = last_update_tick_ ? static_cast<float>(lv_tick_diff(now, last_update_tick_)) / 1000.0f : 0.0f;
    last_update_tick_ = now;
    show_gear(gear_.update(static_cast<float>(m.speed), static_cast<float>(m.rpm), dt));

    std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(m.speed));
    set_text(speed_value_, text);
    lv_obj_set_style_text_color(speed_value_, lv_color_hex(t.primary), 0);

    // Session peaks.
    if (m.rpm > peak_rpm_ && m.rpm <= 9000)
    {
        peak_rpm_ = m.rpm;
        std::snprintf(text, sizeof(text), "MAX %u", static_cast<unsigned>(peak_rpm_));
        set_text(rpm_peak_, text);
    }
    if (m.speed > peak_speed_ && m.speed <= 300)
    {
        peak_speed_ = m.speed;
        std::snprintf(text, sizeof(text), "MAX %u", static_cast<unsigned>(peak_speed_));
        set_text(speed_peak_, text);
    }

    const bool cold = warmup_.update(m.coolant);
    Status status = Status::READY;
    if (m.rpm >= SHIFT_RPM) status = Status::SHIFT;
    else if (m.rpm >= RUNNING_RPM && cold)
        status = m.rpm >= WarmupTracker::COLD_RPM_LIMIT ? Status::COLD_REV : Status::WARMUP;
    else if (m.rpm >= RUNNING_RPM) status = Status::RUNNING;
    set_status(status);

    // ---- Value grid -------------------------------------------------------------
    const bool running = m.rpm >= RUNNING_RPM;

    if (in_range(m.coolant, -40.0f, 150.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(m.coolant));
        set_cell(cells_[COOLANT], text, m.coolant >= 105.0f ? Level::ALERT : m.coolant >= 100.0f ? Level::WARN
                                       : m.coolant < 60.0f ? Level::COLD : Level::NORMAL);
    }
    else set_cell(cells_[COOLANT], "--", Level::NORMAL);

    if (in_range(m.air_temp, -40.0f, 150.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(m.air_temp));
        // Hot intake air costs power and invites knock.
        set_cell(cells_[AIR], text, m.air_temp >= 60.0f ? Level::ALERT : m.air_temp >= 45.0f ? Level::WARN : Level::NORMAL);
    }
    else set_cell(cells_[AIR], "--", Level::NORMAL);

    if (in_range(m.battery_voltage, 0.0f, 25.0f))
    {
        const float v = m.battery_voltage;
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(v));
        set_cell(cells_[BATTERY], text, v < 12.0f || v > 15.0f ? Level::ALERT
                                       : running && v < 13.2f ? Level::WARN : Level::NORMAL);
    }
    else set_cell(cells_[BATTERY], "--", Level::NORMAL);

    if (in_range(m.map, 0.05f, 3.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(m.map * 100.0f)); // decoder returns bar
        set_cell(cells_[MAP], text, Level::NORMAL);
    }
    else set_cell(cells_[MAP], "--", Level::NORMAL);

    if (in_range(m.throttle, 0.0f, 100.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(m.throttle));
        set_cell(cells_[TPS], text, Level::NORMAL);
    }
    else set_cell(cells_[TPS], "--", Level::NORMAL);

    if (in_range(m.oxygen, 0.0f, 1.2f))
    {
        std::snprintf(text, sizeof(text), "%.2f", static_cast<double>(m.oxygen));
        set_cell(cells_[OXYGEN], text, Level::NORMAL);
        // Lambda state needs a running engine; a cold sensor reads lean, so
        // no colour until the engine is warm.
        if (!running)
            set_cell(cells_[LAMBDA], "--", Level::NORMAL);
        else
        {
            const bool lean = m.oxygen < O2_LEAN_V;
            const bool rich = m.oxygen > O2_RICH_V;
            set_cell(cells_[LAMBDA], lean ? "POBRE" : rich ? "RICA" : "IDEAL",
                     cold ? Level::NORMAL : lean ? Level::LEAN : rich ? Level::RICH : Level::IDEAL);
        }
    }
    else
    {
        set_cell(cells_[OXYGEN], "--", Level::NORMAL);
        set_cell(cells_[LAMBDA], "--", Level::NORMAL);
    }

    if (in_range(m.ign_adv, -30.0f, 70.0f))
    {
        std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(m.ign_adv));
        set_cell(cells_[ADVANCE], text, Level::NORMAL);
    }
    else set_cell(cells_[ADVANCE], "--", Level::NORMAL);
}
