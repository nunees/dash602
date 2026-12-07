#pragma once
#include <cstdint>
#include "lvgl.h"
#include "gauge_tile.hpp"
#include "theme_manager.hpp"

struct ConnectionStatus {
    bool ecu_online = false;         // successful, recent ALDL frames
    bool espnow_online = false;      // recent radio reception (NOT only peer registered)
    bool dashboard_peer_known = false;
    bool vehicle_peer_known = false;
    char dashboard_mac[18]{};
    char vehicle_mac[18]{};
    uint32_t last_frame_age_ms = UINT32_MAX;
    uint32_t received_packets = 0;
    uint32_t dropped_packets = 0;
    uint32_t rejected_packets = 0;
};

// Link health, same visual language as the other screens.
//
//  +--------------------------------------------------+
//  | FAN PMP CHK      ( CONECTADO )     LINK / STATUS |
//  | +----------------------------------------------+ |
//  | |  (o)----ESP-NOW----(o)------ALDL------(o)    | |
//  | | PAINEL            PONTE              ECU     | |
//  | +----------------------------------------------+ |
//  | [ QUALIDADE 99.6% ===== ] [ ULTIMO DADO 180 ms ] |
//  | [ RECEBIDOS ] [ PERDIDOS ] [ REJEITADOS ]        |
//  | PAINEL 24:0A:..        VEICULO 0C:DC:..  cripto  |
//  +--------------------------------------------------+
class ConnectionsScreen {
public:
    explicit ConnectionsScreen(ThemeManager &theme) : theme_(theme) {}
    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    void update(const ConnectionStatus &status);
    lv_obj_t *get_screen() const { return screen_; }
private:
    // One node of the link chain: coloured circle with an icon.
    struct Node {
        lv_obj_t *circle = nullptr;
        lv_obj_t *icon = nullptr;
        uint32_t color = 0xFFFFFFFF;
    };
    struct Link {
        lv_obj_t *line = nullptr;
        lv_obj_t *label = nullptr;
        uint32_t color = 0xFFFFFFFF;
    };

    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;
    Node dash_node_, bridge_node_, ecu_node_;
    Link radio_link_, aldl_link_;
    GaugeTile quality_, age_;
    GaugeTile received_, dropped_, rejected_;
    lv_obj_t *vehicle_mac_ = nullptr;
    lv_obj_t *dashboard_mac_ = nullptr;
    uint8_t pill_state_ = 0xFF;

    void build_chain(const Theme &theme);
    void set_node(Node &node, uint32_t color);
    void set_link(Link &link, uint32_t color);
    void set_pill(uint8_t state, const char *text, uint32_t bg, uint32_t fg);
};
