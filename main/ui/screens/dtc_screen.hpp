#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "lvgl.h"
#include "kw81_dtc_decoder.hpp"
#include "theme_manager.hpp"

// Presentation only: bit decoding lives in Kw81Dtc (ecu/dtc). The ECU clear
// command is NOT sent from here; TelemetryRefresh polls take_clear_request()
// and forwards it to TelemetryManager outside the LVGL lock.
class DtcScreen
{
public:
    enum class Status : uint8_t { ACTIVE, STORED, ACTIVE_STORED, PENDING, UNMAPPED };

    struct Entry
    {
        char code[12] { };
        char description[64] { };
        Status status = Status::ACTIVE;
    };

    explicit DtcScreen(ThemeManager &theme_manager);

    // All public UI methods must run within the LVGL task or with LVGL locked.
    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    lv_obj_t *get_screen() const;

    // set_codes(nullptr, 0) means a successful, validated scan with zero DTCs.
    void set_codes(const Entry *entries, std::size_t count);
    void show_unavailable();
    void show_reading();
    void show_error();
    void apply_theme();
    void next_page();
    void previous_page();

    // Ten fault bytes from block 0xFC. Identical successive samples are
    // ignored, so it is safe to call on every 250 ms telemetry refresh.
    void show_fault_bytes(const Kw81Dtc::Bytes &flags);

    // true once per confirmed user request to erase the ECU codes.
    bool take_clear_request();
    // Call when the clear packet could not be queued.
    void clear_request_failed();

private:
    static constexpr lv_coord_t SCREEN_WIDTH = 320;
    static constexpr lv_coord_t SCREEN_HEIGHT = 240;
    static constexpr std::size_t MAX_CODES = 24;
    static constexpr std::size_t ROWS_PER_PAGE = 2;
    static constexpr uint32_t CONFIRM_TIMEOUT_MS = 3000;
    static constexpr uint32_t CLEAR_TIMEOUT_MS = 6000;

    enum class ViewState : uint8_t { UNAVAILABLE, READING, ERROR, READY };
    enum class ClearState : uint8_t { IDLE, CONFIRM, SENT };
    enum class ClearFeedback : uint8_t { NONE, CLEARED, STILL_ACTIVE, FAILED };

    // One fault card: colour stripe | big code | status chip + description.
    struct Row
    {
        lv_obj_t *container = nullptr;
        lv_obj_t *stripe = nullptr;
        lv_obj_t *caption = nullptr;
        lv_obj_t *code = nullptr;
        lv_obj_t *status = nullptr;
        lv_obj_t *description = nullptr;
    };

    ThemeManager &theme_manager_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *status_pill_ = nullptr;

    // Summary card: count badge, headline, detail line, page indicator.
    lv_obj_t *badge_ = nullptr;
    lv_obj_t *badge_label_ = nullptr;
    lv_obj_t *headline_ = nullptr;
    lv_obj_t *detail_ = nullptr;
    lv_obj_t *page_label_ = nullptr;

    std::array<Row, ROWS_PER_PAGE> rows_ { };
    std::array<Entry, MAX_CODES> entries_ { };

    lv_obj_t *previous_button_ = nullptr;
    lv_obj_t *next_button_ = nullptr;
    lv_obj_t *clear_button_ = nullptr;
    lv_obj_t *previous_button_label_ = nullptr;
    lv_obj_t *next_button_label_ = nullptr;
    lv_obj_t *clear_button_label_ = nullptr;
    lv_timer_t *clear_timer_ = nullptr;

    std::size_t code_count_ = 0;
    std::size_t page_ = 0;
    bool truncated_ = false;
    ViewState view_state_ = ViewState::UNAVAILABLE;

    Kw81Dtc::Bytes last_flags_ { };
    bool flags_ready_ = false;

    ClearState clear_state_ = ClearState::IDLE;
    ClearFeedback clear_feedback_ = ClearFeedback::NONE;
    uint32_t clear_state_since_ = 0;
    bool clear_requested_ = false;

    void set_view_state(ViewState state);
    void render();
    void render_summary(const Theme &theme);
    void set_summary(const char *badge, uint32_t badge_color, const char *headline,
                     uint32_t headline_color, const char *detail);
    void set_pill(const char *text, uint32_t bg, uint32_t fg);
    void render_row(Row &row, const Entry &entry);
    void show_message(const char *symbol, const char *heading, const char *message, uint32_t color);
    void hide_row(Row &row);
    void update_pager(bool enabled, std::size_t pages);
    void update_clear_button();
    void set_clear_state(ClearState state);
    void on_clear_clicked();
    void on_clear_timer();
    lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t width);
    lv_obj_t *make_button(lv_coord_t x, lv_coord_t width, const char *text, lv_event_cb_t callback, lv_obj_t **label_out);

    static void previous_clicked(lv_event_t *event);
    static void next_clicked(lv_event_t *event);
    static void clear_clicked(lv_event_t *event);
    static void clear_timer_cb(lv_timer_t *timer);
};
