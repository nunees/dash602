#include "battery_screen.hpp"
#include "screen_ui.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "debug_log.hpp"

static constexpr const char *TAG = "BATTERY_SCREEN";

namespace {
using V = BatteryMonitor::Verdict;

// Chart scale in tenths of a volt: 8.0 .. 13.0 V.
constexpr int32_t CHART_MIN = 80;
constexpr int32_t CHART_MAX = 130;

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (current && std::strcmp(current, text) == 0) return;
    lv_label_set_text(label, text);
}

uint32_t verdict_color(const Theme &t, V v)
{
    switch (v)
    {
        case V::GOOD: return t.success;
        case V::WEAK: return t.attention;
        case V::BAD:
        case V::HIGH: return t.error;
        case V::NONE:
        default:      return t.muted;
    }
}

const char *resting_text(V v) { return v == V::GOOD ? "BOA" : v == V::WEAK ? "FRACA" : v == V::BAD ? "BAIXA" : ""; }
const char *crank_text(V v)   { return v == V::GOOD ? "BOA" : v == V::WEAK ? "FRACA" : v == V::BAD ? "RUIM" : ""; }
const char *charge_text(V v)
{
    return v == V::GOOD ? "OK" : v == V::WEAK ? "BAIXA" : v == V::BAD ? "FALHA" : v == V::HIGH ? "ALTA" : "";
}

void render_tile(GaugeTile &tile, const Theme &t, const char *title, float volts, V verdict, const char *word)
{
    char caption[24];
    if (word[0]) std::snprintf(caption, sizeof(caption), "%s  %s", title, word);
    else std::snprintf(caption, sizeof(caption), "%s", title);
    tile.set_caption(caption);
    if (!std::isfinite(volts))
    {
        tile.set_unavailable("--", t.muted);
        return;
    }
    char value[16];
    std::snprintf(value, sizeof(value), "%.1f V", static_cast<double>(volts));
    tile.set_value(value, verdict == V::GOOD || verdict == V::NONE ? t.primary : verdict_color(t, verdict));
}
} // namespace

void BatteryScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "BATERIA");

    status_pill_ = CorsairUI::label(screen_, "SEM SINAL", &lv_font_montserrat_10, t.bg, 0, 0);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(t.error), 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    live_label_ = CorsairUI::label(screen_, "--.- V", &lv_font_montserrat_42, t.muted, 10, 36, 164);
    state_label_ = CorsairUI::label(screen_, "", &lv_font_montserrat_14, t.primary, 180, 42, 134);
    hint_label_ = CorsairUI::label(screen_, "", &lv_font_montserrat_12, t.text_secondary, 180, 64, 134);

    resting_.create(screen_, t, 6, 98, 98, 60, "REPOUSO", &lv_font_montserrat_18, false);
    crank_.create(screen_, t, 111, 98, 98, 60, "PARTIDA", &lv_font_montserrat_18, false);
    charging_.create(screen_, t, 216, 98, 98, 60, "CARGA", &lv_font_montserrat_18, false);

    CorsairUI::label(screen_, "PARTIDAS: TENSAO MINIMA (ANTIGA > RECENTE)", &lv_font_montserrat_10, t.text_secondary, 8, 164, 304);
    chart_ = lv_chart_create(screen_);
    lv_obj_set_pos(chart_, 6, 178);
    lv_obj_set_size(chart_, 308, 56);
    lv_chart_set_type(chart_, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(chart_, BatteryMonitor::HISTORY);
    lv_chart_set_axis_range(chart_, LV_CHART_AXIS_PRIMARY_Y, CHART_MIN, CHART_MAX);
    lv_chart_set_div_line_count(chart_, 0, 0);
    lv_obj_set_style_bg_color(chart_, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(chart_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(chart_, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_width(chart_, 1, 0);
    lv_obj_set_style_radius(chart_, 8, 0);
    lv_obj_set_style_pad_all(chart_, 6, 0);
    lv_obj_set_style_pad_column(chart_, 10, 0);
    lv_obj_remove_flag(chart_, LV_OBJ_FLAG_CLICKABLE);
    CorsairUI::gesture(chart_);
    series_ = lv_chart_add_series(chart_, lv_color_hex(t.accent), LV_CHART_AXIS_PRIMARY_Y);
    chart_empty_ = CorsairUI::label(screen_, "Nenhuma partida registrada", &lv_font_montserrat_12, t.muted, 6, 198, 308);
    lv_obj_set_style_text_align(chart_empty_, LV_TEXT_ALIGN_CENTER, 0);

    shown_count_ = -1;
    DBG_LOGI(TAG, "Battery screen created");
}

void BatteryScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = status_pill_ = live_label_ = state_label_ = hint_label_ = chart_ = chart_empty_ = nullptr;
    series_ = nullptr;
    resting_ = crank_ = charging_ = GaugeTile { };
    shown_count_ = -1;
}

void BatteryScreen::update(const BatteryMonitor::Snapshot &s, bool online)
{
    if (!screen_)
        return;
    const Theme &t = theme_.get_theme();
    using P = BatteryMonitor::Phase;

    // ---- Phase pill ----------------------------------------------------------
    const char *pill = "SEM SINAL";
    uint32_t pill_bg = t.error, pill_fg = t.bg;
    if (online)
    {
        switch (s.phase)
        {
            case P::OFF:      pill = "MOTOR DESLIGADO"; pill_bg = t.surface_alt; pill_fg = t.text_secondary; break;
            case P::CRANKING: pill = "PARTIDA";         pill_bg = t.attention; break;
            case P::RUNNING:  pill = "MOTOR LIGADO";    pill_bg = t.success; break;
            case P::UNKNOWN:
            default:          pill = "AGUARDANDO";      pill_bg = t.surface_alt; pill_fg = t.text_secondary; break;
        }
    }
    set_text(status_pill_, pill);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(pill_bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(pill_fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    // ---- Live voltage and what it means now ---------------------------------
    char text[40];
    const bool live = online && std::isfinite(s.live_v);
    if (live)
    {
        std::snprintf(text, sizeof(text), "%.1f V", static_cast<double>(s.live_v));
        set_text(live_label_, text);
    }
    else
        set_text(live_label_, "--.- V");

    const char *state = "";
    const char *hint = "";
    uint32_t state_color = t.primary;
    uint32_t live_color = live ? t.primary : t.muted;
    if (live && s.phase == P::RUNNING)
    {
        if (std::isfinite(s.charging_v))
        {
            state = s.charging == V::GOOD ? "Carregando" : s.charging == V::WEAK ? "Carga baixa"
                  : s.charging == V::HIGH ? "Sobrecarga" : "Nao carrega";
            state_color = verdict_color(t, s.charging);
            if (s.charging != V::GOOD) live_color = state_color;
        }
        else
            state = "Estabilizando...";
        hint = "ideal 13.4 - 14.8 V";
    }
    else if (live && s.phase == P::OFF)
    {
        state = s.resting == V::GOOD ? "Em repouso" : s.resting == V::WEAK ? "Carga parcial"
              : s.resting == V::BAD ? "Bateria baixa" : "Medindo...";
        state_color = s.resting == V::NONE ? t.text_secondary : verdict_color(t, s.resting);
        hint = "carregada >= 12.4 V";
    }
    else if (live && s.phase == P::CRANKING)
    {
        state = "Partida";
        hint = "ideal acima de 10.0 V";
    }
    set_text(state_label_, state);
    lv_obj_set_style_text_color(state_label_, lv_color_hex(state_color), 0);
    set_text(hint_label_, hint);
    lv_obj_set_style_text_color(live_label_, lv_color_hex(live_color), 0);

    render_tiles(s);
    render_chart(s);
}

void BatteryScreen::render_tiles(const BatteryMonitor::Snapshot &s)
{
    const Theme &t = theme_.get_theme();
    render_tile(resting_, t, "REPOUSO", s.resting_v, s.resting, resting_text(s.resting));
    const float crank = s.history_count > 0 ? s.history[0].crank_min_v : NAN;
    render_tile(crank_, t, "PARTIDA", crank, s.crank, crank_text(s.crank));
    render_tile(charging_, t, "CARGA", s.charging_v, s.charging, charge_text(s.charging));
}

void BatteryScreen::render_chart(const BatteryMonitor::Snapshot &s)
{
    if (!chart_ || !series_)
        return;
    if (shown_count_ == s.history_count &&
        std::memcmp(&shown_history_, &s.history, sizeof(shown_history_)) == 0)
        return;
    shown_history_ = s.history;
    shown_count_ = s.history_count;

    // Oldest on the left; a start with no captured crank is a gap.
    bool any = false;
    for (std::size_t slot = 0; slot < BatteryMonitor::HISTORY; ++slot)
    {
        const std::size_t age = BatteryMonitor::HISTORY - 1 - slot; // 0 = newest
        int32_t value = LV_CHART_POINT_NONE;
        if (age < s.history_count && std::isfinite(s.history[age].crank_min_v))
        {
            value = std::lround(s.history[age].crank_min_v * 10.0f);
            value = value < CHART_MIN ? CHART_MIN : value > CHART_MAX ? CHART_MAX : value;
            any = true;
        }
        lv_chart_set_value_by_id(chart_, series_, static_cast<uint32_t>(slot), value);
    }
    lv_chart_refresh(chart_);
    if (any) lv_obj_add_flag(chart_empty_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(chart_empty_, LV_OBJ_FLAG_HIDDEN);
}
