#include "connections_screen.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "CONNECTIONS_SCREEN";

namespace {
constexpr lv_coord_t CHAIN_Y = 26;
constexpr lv_coord_t CHAIN_H = 64;
constexpr lv_coord_t NODE_D = 30;
constexpr lv_coord_t NODE_X[3] = {38, 152, 266}; // centres inside the 304 px card
constexpr lv_coord_t NODE_Y = 8;
constexpr lv_coord_t MID_Y = 94;
constexpr lv_coord_t MID_H = 56;
constexpr lv_coord_t STRIP_Y = 154;
constexpr lv_coord_t STRIP_H = 46;
constexpr lv_coord_t MAC_Y = 204;
constexpr uint32_t STALE_MS = 5000; // matches the telemetry connection timeout

lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_add_flag(label, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return label;
}

lv_obj_t *make_box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t color, lv_coord_t radius)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_radius(box, radius, 0);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_shadow_width(box, 0, 0);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(box, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return box;
}

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (current && std::strcmp(current, text) == 0) return; // avoid redraw
    lv_label_set_text(label, text);
}

// "180 ms", "4.2 s", "3 min", "> 1 h".
void format_age(char *b, std::size_t n, uint32_t ms)
{
    if (ms < 1000) std::snprintf(b, n, "%lu ms", static_cast<unsigned long>(ms));
    else if (ms < 60000) std::snprintf(b, n, "%.1f s", static_cast<double>(ms) / 1000.0);
    else if (ms < 3600000) std::snprintf(b, n, "%lu min", static_cast<unsigned long>(ms / 60000));
    else std::snprintf(b, n, "> 1 h");
}
} // namespace

void ConnectionsScreen::create()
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

    status_pill_ = make_label(screen_, "DESCONECTADO", &lv_font_montserrat_10, t.bg);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *section = make_label(screen_, "LINK / STATUS", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_align(section, LV_ALIGN_TOP_RIGHT, -9, 6);

    build_chain(t);

    // ---- Link quality -----------------------------------------------------
    quality_.create(screen_, t, 6, MID_Y, 152, MID_H, "QUALIDADE", &lv_font_montserrat_18, true);
    age_.create(screen_, t, 162, MID_Y, 152, MID_H, "ULTIMO DADO", &lv_font_montserrat_18, true);

    // ---- Counters ---------------------------------------------------------
    received_.create(screen_, t, 6, STRIP_Y, 100, STRIP_H, "RECEBIDOS", &lv_font_montserrat_16, false);
    dropped_.create(screen_, t, 110, STRIP_Y, 100, STRIP_H, "PERDIDOS", &lv_font_montserrat_16, false);
    rejected_.create(screen_, t, 214, STRIP_Y, 100, STRIP_H, "REJEITADOS", &lv_font_montserrat_16, false);

    for (GaugeTile *tile : { &quality_, &age_, &received_, &dropped_, &rejected_ })
        tile->set_unavailable("--", t.muted);

    // ---- MAC addresses ----------------------------------------------------
    lv_obj_t *macs = make_box(screen_, 6, MAC_Y, 308, 30, t.surface, 10);
    lv_obj_set_style_border_color(macs, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_width(macs, 1, 0);
    dashboard_mac_ = make_label(macs, "PAINEL   --:--:--:--:--:--", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_pos(dashboard_mac_, 8, 2);
    vehicle_mac_ = make_label(macs, "VEICULO  --:--:--:--:--:--", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_pos(vehicle_mac_, 8, 15);

    DBG_LOGI(TAG, "Connections screen created");
}

void ConnectionsScreen::build_chain(const Theme &t)
{
    lv_obj_t *card = make_box(screen_, 6, CHAIN_Y, 308, CHAIN_H, t.surface, 10);
    lv_obj_set_style_border_color(card, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_width(card, 1, 0);

    // Links first so the node circles draw on top of the line ends.
    const lv_coord_t line_y = NODE_Y + NODE_D / 2 - 1;
    auto make_link = [&](Link &link, lv_coord_t from, lv_coord_t to, const char *name) {
        link.line = make_box(card, from, line_y, to - from, 3, t.surface_alt, 1);
        link.label = make_label(card, name, &lv_font_montserrat_10, t.muted);
        lv_obj_set_style_text_letter_space(link.label, 1, 0);
        lv_obj_align_to(link.label, link.line, LV_ALIGN_OUT_TOP_MID, 0, -1);
    };
    make_link(radio_link_, NODE_X[0], NODE_X[1], "ESP-NOW");
    make_link(aldl_link_, NODE_X[1], NODE_X[2], "ALDL");

    auto make_node = [&](Node &node, lv_coord_t cx, const char *symbol, const char *name) {
        node.circle = make_box(card, cx - NODE_D / 2, NODE_Y, NODE_D, NODE_D, t.surface_alt, LV_RADIUS_CIRCLE);
        node.icon = make_label(node.circle, symbol, &lv_font_montserrat_14, t.bg);
        lv_obj_center(node.icon);
        lv_obj_t *caption = make_label(card, name, &lv_font_montserrat_10, t.text_secondary);
        lv_obj_set_style_text_letter_space(caption, 1, 0);
        lv_obj_align_to(caption, node.circle, LV_ALIGN_OUT_BOTTOM_MID, 0, 4);
    };
    make_node(dash_node_, NODE_X[0], LV_SYMBOL_HOME, "PAINEL");
    make_node(bridge_node_, NODE_X[1], LV_SYMBOL_WIFI, "PONTE");
    make_node(ecu_node_, NODE_X[2], LV_SYMBOL_SETTINGS, "ECU");

    set_node(dash_node_, t.success); // this device is, by definition, up
    set_node(bridge_node_, t.muted);
    set_node(ecu_node_, t.muted);
}

void ConnectionsScreen::set_node(Node &node, uint32_t color)
{
    if (!node.circle || node.color == color) return;
    node.color = color;
    lv_obj_set_style_bg_color(node.circle, lv_color_hex(color), 0);
}

void ConnectionsScreen::set_link(Link &link, uint32_t color)
{
    if (!link.line || link.color == color) return;
    link.color = color;
    lv_obj_set_style_bg_color(link.line, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(link.label, lv_color_hex(color), 0);
}

void ConnectionsScreen::set_pill(uint8_t state, const char *text, uint32_t bg, uint32_t fg)
{
    if (state == pill_state_ || !status_pill_) return;
    pill_state_ = state;
    lv_label_set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void ConnectionsScreen::update(const ConnectionStatus &s)
{
    if (!screen_) return;
    const Theme &t = theme_.get_theme();

    // ---- Chain + pill ------------------------------------------------------
    // ESP-NOW: radio link to the vehicle bridge. ALDL: the bridge is relaying
    // valid ECU frames (header 2E FC decoded).
    const uint32_t radio = s.espnow_online ? t.success : s.vehicle_peer_known ? t.warning : t.error;
    const uint32_t aldl = s.ecu_online ? t.success : s.espnow_online ? t.warning : t.surface_alt;
    set_link(radio_link_, radio);
    set_node(bridge_node_, s.espnow_online ? t.success : t.surface_alt);
    set_link(aldl_link_, aldl);
    set_node(ecu_node_, s.ecu_online ? t.success : t.surface_alt);

    if (s.ecu_online) set_pill(0, "CONECTADO", t.success, t.bg);
    else if (s.espnow_online) set_pill(1, "SEM DADOS DA ECU", t.warning, t.bg);
    else if (s.vehicle_peer_known) set_pill(2, "AGUARDANDO PONTE", t.surface_alt, t.text_secondary);
    else set_pill(3, "DESCONECTADO", t.error, t.bg);

    char b[48];

    // ---- Quality: share of all traffic that was accepted --------------------
    const uint64_t total = static_cast<uint64_t>(s.received_packets) + s.dropped_packets + s.rejected_packets;
    if (total > 0)
    {
        const double pct = 100.0 * s.received_packets / static_cast<double>(total);
        const uint32_t c = pct >= 98.0 ? t.success : pct >= 90.0 ? t.warning : t.error;
        std::snprintf(b, sizeof(b), pct >= 99.95 ? "100%%" : "%.1f%%", pct);
        quality_.set_value(b, pct >= 98.0 ? t.primary : c);
        quality_.set_level(static_cast<float>(pct / 100.0), c);
    }
    else quality_.set_unavailable("--", t.muted);

    // ---- Age: bar drains as the last packet gets older ----------------------
    if (s.last_frame_age_ms == UINT32_MAX)
    {
        age_.set_unavailable("nunca", t.muted);
    }
    else
    {
        const uint32_t ms = s.last_frame_age_ms;
        const uint32_t c = ms > STALE_MS ? t.error : ms > 1000 ? t.warning : t.success;
        format_age(b, sizeof(b), ms);
        age_.set_value(b, ms > 1000 ? c : t.primary);
        age_.set_level(1.0f - static_cast<float>(ms > STALE_MS ? STALE_MS : ms) / STALE_MS, c);
    }

    // ---- Counters -----------------------------------------------------------
    std::snprintf(b, sizeof(b), "%lu", static_cast<unsigned long>(s.received_packets));
    received_.set_value(b, s.received_packets ? t.primary : t.muted);

    auto lossy = [&](GaugeTile &tile, uint32_t n) {
        std::snprintf(b, sizeof(b), "%lu", static_cast<unsigned long>(n));
        const double pct = total ? 100.0 * n / static_cast<double>(total) : 0.0;
        tile.set_value(b, n == 0 ? t.primary : pct >= 5.0 ? t.error : t.warning);
    };
    lossy(dropped_, s.dropped_packets);
    lossy(rejected_, s.rejected_packets);

    // ---- MACs ---------------------------------------------------------------
    std::snprintf(b, sizeof(b), "PAINEL   %.17s", s.dashboard_peer_known ? s.dashboard_mac : "--:--:--:--:--:--");
    set_text(dashboard_mac_, b);
    std::snprintf(b, sizeof(b), "VEICULO  %.17s%s", s.vehicle_peer_known ? s.vehicle_mac : "--:--:--:--:--:--",
                  s.vehicle_peer_known ? "   " LV_SYMBOL_OK " cripto" : "");
    set_text(vehicle_mac_, b);
}

void ConnectionsScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = status_pill_ = vehicle_mac_ = dashboard_mac_ = nullptr;
    dash_node_ = bridge_node_ = ecu_node_ = Node { };
    radio_link_ = aldl_link_ = Link { };
    quality_ = age_ = received_ = dropped_ = rejected_ = GaugeTile { };
    pill_state_ = 0xFF;
}
