#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "lvgl.h"
#include "maintenance_service.hpp"
#include "number_pad.hpp"
#include "theme_manager.hpp"

// Distance-based maintenance schedule: odometer, items sorted by urgency,
// an editor panel and a numeric keypad. Edits go straight to
// MaintenanceService (which persists them).
//
//  +--------------------------------------------------+
//  | FAN PMP CHK REC                       MANUTENCAO |
//  | ODOMETRO   123.456 km                 [AJUSTAR]  |
//  | OLEO DO MOTOR               faltam 450 km        |
//  | ===============================--                |
//  | CORREIA DENTADA             faltam 22.300 km     |
//  | ...                                              |
//  | [<] 1/2 [>]                     [+ ADICIONAR]    |
//  +--------------------------------------------------+
//
// The editor and keypad are full-screen panels created on demand. They do
// not bubble touch events, so a swipe on them never changes the page.
class MaintenanceScreen
{
public:
    explicit MaintenanceScreen(ThemeManager &theme) : theme_(theme) {}

    void attach(MaintenanceService *service) { service_ = service; }
    void create();
    // Frees every LVGL object of this page; create() builds it again.
    void destroy();
    // Under the LVGL lock, while visible. Redraws only what changed.
    void update(const MaintenanceService::Snapshot &snapshot);
    lv_obj_t *get_screen() const { return screen_; }

private:
    static constexpr std::size_t ROWS = 4;
    static constexpr uint32_t DELETE_CONFIRM_MS = 3000;

    enum class Field : uint8_t { NONE, ODOMETER, INTERVAL, LAST_SERVICE };

    struct Row
    {
        lv_obj_t *card = nullptr;
        lv_obj_t *name = nullptr;
        lv_obj_t *status = nullptr;
        lv_obj_t *bar = nullptr;
    };

    ThemeManager &theme_;
    MaintenanceService *service_ = nullptr;
    MaintenanceService::Snapshot data_ { };
    bool has_data_ = false;

    // ---- List ----
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *odometer_label_ = nullptr;
    lv_obj_t *empty_label_ = nullptr;
    lv_obj_t *page_label_ = nullptr;
    lv_obj_t *prev_button_ = nullptr;
    lv_obj_t *next_button_ = nullptr;
    lv_obj_t *add_button_ = nullptr;
    std::array<Row, ROWS> rows_ { };
    std::array<uint8_t, Maintenance::MAX_ITEMS> order_ { }; // used slots, most urgent first
    std::size_t order_count_ = 0;
    std::size_t page_ = 0;

    // ---- Editor ----
    lv_obj_t *editor_ = nullptr;
    lv_obj_t *kind_dropdown_ = nullptr;
    lv_obj_t *interval_label_ = nullptr;
    lv_obj_t *last_label_ = nullptr;
    lv_obj_t *next_label_ = nullptr;
    lv_obj_t *delete_button_ = nullptr;
    lv_obj_t *delete_label_ = nullptr;
    lv_obj_t *error_label_ = nullptr;
    std::size_t edit_slot_ = Maintenance::MAX_ITEMS;
    bool edit_is_new_ = false;
    Maintenance::Item draft_ { };
    uint32_t delete_armed_at_ = 0;

    // ---- Keypad ----
    NumberPad pad_;
    Field keypad_field_ = Field::NONE;

    void render_all();
    void render_odometer();
    void render_list();
    void render_row(const Row &row, const Maintenance::Item &item);

    void open_editor(std::size_t slot, bool is_new);
    void close_editor();
    void render_editor();
    void render_delete();

    void open_keypad(Field field, uint32_t value);
    bool apply_keypad(uint32_t value);
    static bool on_pad_submit(double value, void *context);

    void reload();
    lv_obj_t *panel();

    static void on_row(lv_event_t *event);
    static void on_page(lv_event_t *event);
    static void on_add(lv_event_t *event);
    static void on_adjust_odometer(lv_event_t *event);
    static void on_kind(lv_event_t *event);
    static void on_edit_interval(lv_event_t *event);
    static void on_edit_last(lv_event_t *event);
    static void on_last_now(lv_event_t *event);
    static void on_save(lv_event_t *event);
    static void on_cancel(lv_event_t *event);
    static void on_delete(lv_event_t *event);
};
