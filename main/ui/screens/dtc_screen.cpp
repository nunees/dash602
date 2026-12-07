#include "dtc_screen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "esp_log.h"
#include "theme.hpp"
#include "ui_factory.hpp"
#include "debug_log.hpp"

static constexpr const char *TAG = "DTC_SCREEN";

namespace {
constexpr lv_coord_t SUMMARY_Y = 28;
constexpr lv_coord_t SUMMARY_H = 46;
constexpr lv_coord_t ROW_Y[2] = {80, 141};
constexpr lv_coord_t ROW_HEIGHT = 57;
constexpr lv_coord_t BUTTON_Y = 204;
constexpr lv_coord_t BUTTON_HEIGHT = 30;

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0) lv_label_set_text(label, text);
}

void style_pill(lv_obj_t *label)
{
    lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(label, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(label, 7, 0);
    lv_obj_set_style_pad_ver(label, 2, 0);
    lv_obj_set_style_text_letter_space(label, 1, 0);
}

lv_obj_t *flat_card(lv_obj_t *parent, const Theme &t, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_clip_corner(card, true, 0); // keeps the stripe inside the rounded corner
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    return card;
}

const char *status_text(DtcScreen::Status status)
{
    switch (status)
    {
        case DtcScreen::Status::ACTIVE: return "ATUAL";
        case DtcScreen::Status::STORED: return "MEMORIA";
        case DtcScreen::Status::ACTIVE_STORED: return "ATUAL + MEMORIA";
        case DtcScreen::Status::PENDING: return "PENDENTE";
        case DtcScreen::Status::UNMAPPED: return "N/MAP";
    }
    return "---";
}

uint32_t status_color(DtcScreen::Status status, const Theme &theme)
{
    switch (status)
    {
        case DtcScreen::Status::ACTIVE: return theme.error;
        case DtcScreen::Status::ACTIVE_STORED: return theme.error;
        case DtcScreen::Status::STORED: return theme.warning;
        case DtcScreen::Status::PENDING: return theme.info;
        case DtcScreen::Status::UNMAPPED: return theme.muted;
    }
    return theme.muted;
}

DtcScreen::Status fault_status(const Kw81Dtc::Fault &fault)
{
    if (fault.current && fault.stored) return DtcScreen::Status::ACTIVE_STORED;
    if (fault.current) return DtcScreen::Status::ACTIVE;
    return DtcScreen::Status::STORED;
}

// Keep normal LVGL PRESSING/RELEASED events bubbling to ScreenManager.
void navigation_friendly(lv_obj_t *obj)
{
    if (obj == nullptr) return;
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}
} // namespace

DtcScreen::DtcScreen(ThemeManager &theme_manager)
    : theme_manager_(theme_manager)
{
}

lv_obj_t *DtcScreen::get_screen() const { return screen_; }

lv_obj_t *DtcScreen::make_label(lv_obj_t *parent, const char *text,
                               const lv_font_t *font, uint32_t color,
                               lv_coord_t x, lv_coord_t y, lv_coord_t width)
{
    lv_obj_t *label = UiFactory::create_label(parent, text, font, color);
    if (label == nullptr) return nullptr;
    lv_obj_set_pos(label, x, y);
    if (width > 0)
    {
        lv_obj_set_width(label, width);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    }
    navigation_friendly(label);
    return label;
}

lv_obj_t *DtcScreen::make_button(lv_coord_t x, lv_coord_t width, const char *text,
                                 lv_event_cb_t callback, lv_obj_t **label_out)
{
    lv_obj_t *button = lv_button_create(screen_);
    if (!button) return nullptr;
    lv_obj_set_pos(button, x, BUTTON_Y);
    lv_obj_set_size(button, width, BUTTON_HEIGHT);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, this);
    navigation_friendly(button);

    const Theme &theme = theme_manager_.get_theme();
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(theme.border), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(theme.surface_alt), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(theme.accent_secondary), LV_STATE_PRESSED);
    // Disabled: same surface, dimmed text, instead of LVGL's grey default.
    lv_obj_set_style_bg_color(button, lv_color_hex(theme.surface), LV_STATE_DISABLED);
    lv_obj_set_style_border_color(button, lv_color_hex(theme.surface_alt), LV_STATE_DISABLED);
    lv_obj_set_style_text_opa(button, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_t *label = UiFactory::create_label(button, text, &lv_font_montserrat_14, theme.primary);
    if (label) lv_obj_center(label);
    navigation_friendly(label);
    if (label_out) *label_out = label;
    return button;
}

void DtcScreen::create()
{
    if (screen_ != nullptr) return;

    const Theme &theme = theme_manager_.get_theme();
    screen_ = lv_obj_create(nullptr);
    if (!screen_)
    {
        ESP_LOGE(TAG, "Failed to create DTC screen");
        return;
    }
    lv_obj_set_size(screen_, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(theme.bg), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen_, 0, 0);
    lv_obj_set_style_border_width(screen_, 0, 0);
    lv_obj_set_style_radius(screen_, 0, 0);
    navigation_friendly(screen_);

    // ---- Status bar (same as Dashboard / Fuel) ----------------------------
    // Fan / pump / check-engine icons sit at the top-left (HeaderStatus on
    // the top layer, shared by all screens); keep x < 84 free here.

    status_pill_ = make_label(screen_, "INDISPONIVEL", &lv_font_montserrat_10, theme.bg, 0, 0, 0);
    style_pill(status_pill_);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *title = make_label(screen_, "DIAGNOSTICO", &lv_font_montserrat_10, theme.text_secondary, 0, 0, 0);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -9, 6);

    // ---- Summary card: [badge] headline / detail ............ 1/2 ----------
    lv_obj_t *summary = flat_card(screen_, theme, 8, SUMMARY_Y, 304, SUMMARY_H);
    navigation_friendly(summary);
    badge_ = lv_obj_create(summary);
    lv_obj_set_size(badge_, 32, 32);
    lv_obj_align(badge_, LV_ALIGN_LEFT_MID, 7, 0);
    lv_obj_set_style_radius(badge_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(badge_, 0, 0);
    lv_obj_set_style_pad_all(badge_, 0, 0);
    lv_obj_set_style_bg_color(badge_, lv_color_hex(theme.surface_alt), 0);
    navigation_friendly(badge_);
    badge_label_ = make_label(badge_, "--", &lv_font_montserrat_16, theme.bg, 0, 0, 0);
    lv_obj_center(badge_label_);

    headline_ = make_label(summary, "INDISPONIVEL", &lv_font_montserrat_14, theme.primary, 48, 6, 200);
    detail_ = make_label(summary, "", &lv_font_montserrat_10, theme.text_secondary, 48, 26, 200);
    page_label_ = make_label(summary, "", &lv_font_montserrat_12, theme.muted, 0, 0, 0);
    lv_obj_align(page_label_, LV_ALIGN_RIGHT_MID, -10, 0);

    // ---- Fault rows ---------------------------------------------------------
    for (std::size_t i = 0; i < ROWS_PER_PAGE; ++i)
    {
        Row &row = rows_[i];
        row.container = flat_card(screen_, theme, 8, ROW_Y[i], 304, ROW_HEIGHT);
        if (!row.container) continue;
        navigation_friendly(row.container);

        row.stripe = lv_obj_create(row.container);
        lv_obj_set_pos(row.stripe, 0, 0);
        lv_obj_set_size(row.stripe, 4, ROW_HEIGHT);
        lv_obj_set_style_radius(row.stripe, 0, 0);
        lv_obj_set_style_border_width(row.stripe, 0, 0);
        lv_obj_set_style_bg_color(row.stripe, lv_color_hex(theme.muted), 0);
        navigation_friendly(row.stripe);

        row.caption = make_label(row.container, "COD", &lv_font_montserrat_10, theme.text_secondary, 12, 6, 48);
        lv_obj_set_style_text_align(row.caption, LV_TEXT_ALIGN_CENTER, 0);
        row.code = make_label(row.container, "--", &lv_font_montserrat_28, theme.primary, 12, 20, 48);
        lv_obj_set_style_text_align(row.code, LV_TEXT_ALIGN_CENTER, 0);

        row.status = make_label(row.container, "", &lv_font_montserrat_10, theme.bg, 68, 6, 0);
        style_pill(row.status);
        row.description = make_label(row.container, "", &lv_font_montserrat_12, theme.text_secondary, 68, 24, 228);
        lv_obj_set_height(row.description, 30);
        lv_label_set_long_mode(row.description, LV_LABEL_LONG_DOT); // wraps to 2 lines, then "..."
    }

    // [ < ]  [      LIMPAR      ]  [ > ]
    previous_button_ = make_button(8, 52, LV_SYMBOL_LEFT, previous_clicked,
                                   &previous_button_label_);
    clear_button_ = make_button(68, 184, LV_SYMBOL_TRASH "  LIMPAR FALHAS", clear_clicked,
                                &clear_button_label_);
    next_button_ = make_button(260, 52, LV_SYMBOL_RIGHT, next_clicked,
                               &next_button_label_);

    // Drives the confirm/clear timeouts; paused while idle.
    clear_timer_ = lv_timer_create(clear_timer_cb, 250, this);
    if (clear_timer_) lv_timer_pause(clear_timer_);

    render();
    apply_theme();
    DBG_LOGI(TAG, "DTC screen created (%dx%d)", SCREEN_WIDTH, SCREEN_HEIGHT);
}

void DtcScreen::set_view_state(ViewState state)
{
    view_state_ = state;
    if (state != ViewState::READY) flags_ready_ = false;
}

void DtcScreen::set_codes(const Entry *entries, std::size_t count)
{
    if (count != 0 && entries == nullptr)
    {
        ESP_LOGW(TAG, "Invalid DTC list");
        return;
    }
    code_count_ = std::min(count, MAX_CODES);
    truncated_ = count > MAX_CODES;
    for (std::size_t i = 0; i < code_count_; ++i)
    {
        entries_[i] = entries[i];
        entries_[i].code[sizeof(entries_[i].code) - 1] = '\0';
        entries_[i].description[sizeof(entries_[i].description) - 1] = '\0';
    }
    page_ = 0;
    set_view_state(ViewState::READY);
    render();
}

// The refresh task calls these every 250 ms while data is missing:
// only rebuild the LVGL labels when the state actually changes.
void DtcScreen::show_unavailable()
{
    if (view_state_ == ViewState::UNAVAILABLE) return;
    code_count_ = 0;
    page_ = 0;
    truncated_ = false;
    set_view_state(ViewState::UNAVAILABLE);
    render();
}

void DtcScreen::show_reading()
{
    if (view_state_ == ViewState::READING) return;
    code_count_ = 0;
    page_ = 0;
    truncated_ = false;
    set_view_state(ViewState::READING);
    render();
}

void DtcScreen::show_error()
{
    if (view_state_ == ViewState::ERROR) return;
    code_count_ = 0;
    page_ = 0;
    truncated_ = false;
    set_view_state(ViewState::ERROR);
    render();
}

void DtcScreen::show_fault_bytes(const Kw81Dtc::Bytes &flags)
{
    // Identical packets every 250 ms: keep the current page and labels.
    if (flags_ready_ && view_state_ == ViewState::READY && flags == last_flags_)
        return;

    const bool had_flags = flags_ready_;
    last_flags_ = flags;

    std::array<Kw81Dtc::Fault, MAX_CODES> faults { };
    const std::size_t total = Kw81Dtc::decode(flags, faults.data(), faults.size());

    code_count_ = std::min(total, MAX_CODES);
    truncated_ = total > MAX_CODES;
    for (std::size_t i = 0; i < code_count_; ++i)
    {
        const Kw81Dtc::Fault &fault = faults[i];
        Entry &entry = entries_[i];
        entry = {};
        if (fault.code != 0)
        {
            std::snprintf(entry.code, sizeof(entry.code), "%02u",
                          static_cast<unsigned>(fault.code));
            const char *text = Kw81Dtc::description(fault.code);
            std::snprintf(entry.description, sizeof(entry.description), "%s",
                          text ? text : "Sem descricao no J2K");
            entry.status = fault_status(fault);
        }
        else
        {
            // Empty slot in the ROM table: show the position for debugging.
            std::snprintf(entry.code, sizeof(entry.code), "??");
            std::snprintf(entry.description, sizeof(entry.description),
                          "Posicao %02u vazia na tabela da ROM",
                          static_cast<unsigned>(fault.index));
            entry.status = Status::UNMAPPED;
        }
        DBG_LOGI(TAG, "DTC %s idx=%u byte=%u atual=%u memoria=%u",
                 entry.code, static_cast<unsigned>(fault.index),
                 static_cast<unsigned>(fault.byte_index),
                 fault.current ? 1U : 0U, fault.stored ? 1U : 0U);
    }

    // A clear is confirmed as soon as the ECU reports no codes.
    if (clear_state_ == ClearState::SENT && code_count_ == 0)
    {
        clear_feedback_ = ClearFeedback::CLEARED;
        set_clear_state(ClearState::IDLE);
    }
    else if (clear_state_ != ClearState::SENT && had_flags)
    {
        clear_feedback_ = ClearFeedback::NONE; // New reading: drop old result.
    }

    page_ = 0;
    set_view_state(ViewState::READY);
    flags_ready_ = true;
    render();
}

bool DtcScreen::take_clear_request()
{
    const bool requested = clear_requested_;
    clear_requested_ = false;
    return requested;
}

void DtcScreen::clear_request_failed()
{
    clear_requested_ = false;
    clear_feedback_ = ClearFeedback::FAILED;
    set_clear_state(ClearState::IDLE);
    render();
}

void DtcScreen::set_clear_state(ClearState state)
{
    clear_state_ = state;
    clear_state_since_ = lv_tick_get();
    if (clear_timer_)
    {
        if (state == ClearState::IDLE) lv_timer_pause(clear_timer_);
        else lv_timer_resume(clear_timer_);
    }
}

void DtcScreen::on_clear_clicked()
{
    switch (clear_state_)
    {
        case ClearState::IDLE:
            if (view_state_ != ViewState::READY || code_count_ == 0) return;
            clear_feedback_ = ClearFeedback::NONE;
            set_clear_state(ClearState::CONFIRM);
            break;
        case ClearState::CONFIRM:
            DBG_LOGI(TAG, "DTC clear confirmed by user");
            clear_requested_ = true;
            set_clear_state(ClearState::SENT);
            break;
        case ClearState::SENT:
            return; // Waiting for the ECU; ignore repeated taps.
    }
    render();
}

void DtcScreen::on_clear_timer()
{
    const uint32_t elapsed = lv_tick_elaps(clear_state_since_);
    if (clear_state_ == ClearState::CONFIRM && elapsed >= CONFIRM_TIMEOUT_MS)
    {
        set_clear_state(ClearState::IDLE);
        render();
    }
    else if (clear_state_ == ClearState::SENT && elapsed >= CLEAR_TIMEOUT_MS)
    {
        // Current faults are set again by the ECU right after a clear.
        if (view_state_ != ViewState::READY) clear_feedback_ = ClearFeedback::FAILED;
        else clear_feedback_ = code_count_ == 0 ? ClearFeedback::CLEARED
                                                : ClearFeedback::STILL_ACTIVE;
        ESP_LOGW(TAG, "DTC clear finished with %u code(s) remaining",
                 static_cast<unsigned>(code_count_));
        set_clear_state(ClearState::IDLE);
        render();
    }
}

void DtcScreen::hide_row(Row &row)
{
    if (row.container) lv_obj_add_flag(row.container, LV_OBJ_FLAG_HIDDEN);
}

void DtcScreen::show_message(const char *symbol, const char *heading, const char *message, uint32_t color)
{
    Row &first = rows_[0];
    if (first.container)
    {
        const Theme &theme = theme_manager_.get_theme();
        lv_obj_remove_flag(first.container, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(first.stripe, lv_color_hex(color), 0);
        set_text(first.caption, "");
        set_text(first.code, symbol);
        lv_obj_set_style_text_color(first.code, lv_color_hex(color), 0);
        set_text(first.status, heading);
        lv_obj_set_style_bg_color(first.status, lv_color_hex(color), 0);
        lv_obj_set_style_text_color(first.status, lv_color_hex(theme.bg), 0);
        set_text(first.description, message);
    }
    hide_row(rows_[1]);
}

void DtcScreen::render_row(Row &row, const Entry &entry)
{
    if (!row.container) return;
    const Theme &theme = theme_manager_.get_theme();
    const uint32_t color = status_color(entry.status, theme);
    lv_obj_remove_flag(row.container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(row.stripe, lv_color_hex(color), 0);
    set_text(row.caption, "COD");
    set_text(row.code, entry.code[0] ? entry.code : "--");
    lv_obj_set_style_text_color(row.code, lv_color_hex(theme.primary), 0);
    set_text(row.status, status_text(entry.status));
    lv_obj_set_style_bg_color(row.status, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(row.status, lv_color_hex(theme.bg), 0);
    set_text(row.description, entry.description[0] ? entry.description : "Descricao nao disponivel");
    lv_obj_set_style_text_color(row.description, lv_color_hex(theme.text_secondary), 0);
}

void DtcScreen::update_pager(bool enabled, std::size_t pages)
{
    if (previous_button_)
    {
        if (enabled && page_ > 0) lv_obj_remove_state(previous_button_, LV_STATE_DISABLED);
        else lv_obj_add_state(previous_button_, LV_STATE_DISABLED);
    }
    if (next_button_)
    {
        if (enabled && page_ + 1 < pages) lv_obj_remove_state(next_button_, LV_STATE_DISABLED);
        else lv_obj_add_state(next_button_, LV_STATE_DISABLED);
    }

    char page[16]{};
    if (enabled && pages > 1)
        std::snprintf(page, sizeof(page), "%u/%u",
                      static_cast<unsigned>(page_ + 1), static_cast<unsigned>(pages));
    set_text(page_label_, page);
}

void DtcScreen::update_clear_button()
{
    if (!clear_button_) return;
    const Theme &theme = theme_manager_.get_theme();

    const char *text = LV_SYMBOL_TRASH "  LIMPAR FALHAS";
    uint32_t bg = theme.surface_alt, fg = theme.error, border = theme.error;
    bool enabled = view_state_ == ViewState::READY && code_count_ > 0;
    switch (clear_state_)
    {
        case ClearState::IDLE: break;
        case ClearState::CONFIRM:
            text = "TOQUE PARA CONFIRMAR";
            bg = theme.error; fg = theme.bg; border = theme.error;
            enabled = true;
            break;
        case ClearState::SENT:
            text = LV_SYMBOL_REFRESH "  APAGANDO...";
            fg = theme.info; border = theme.info;
            enabled = false;
            break;
    }

    set_text(clear_button_label_, text);
    lv_obj_set_style_bg_color(clear_button_, lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(clear_button_, lv_color_hex(border), 0);
    if (clear_button_label_) lv_obj_set_style_text_color(clear_button_label_, lv_color_hex(fg), 0);
    if (enabled) lv_obj_remove_state(clear_button_, LV_STATE_DISABLED);
    else lv_obj_add_state(clear_button_, LV_STATE_DISABLED);
}

void DtcScreen::set_pill(const char *text, uint32_t bg, uint32_t fg)
{
    if (!status_pill_) return;
    set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void DtcScreen::set_summary(const char *badge, uint32_t badge_color, const char *headline,
                            uint32_t headline_color, const char *detail)
{
    const Theme &theme = theme_manager_.get_theme();
    set_text(badge_label_, badge);
    lv_obj_set_style_bg_color(badge_, lv_color_hex(badge_color), 0);
    lv_obj_set_style_text_color(badge_label_, lv_color_hex(theme.bg), 0);
    set_text(headline_, headline);
    lv_obj_set_style_text_color(headline_, lv_color_hex(headline_color), 0);
    set_text(detail_, detail);
}

// READY state: count badge, headline (clear feedback has priority), and a
// breakdown of current vs. memory-only codes.
void DtcScreen::render_summary(const Theme &theme)
{
    std::size_t active = 0, stored = 0;
    for (std::size_t i = 0; i < code_count_; ++i)
    {
        const Status st = entries_[i].status;
        if (st == Status::ACTIVE || st == Status::ACTIVE_STORED) ++active;
        else if (st == Status::STORED) ++stored;
    }

    char badge[8], detail[48];
    std::snprintf(badge, sizeof(badge), "%u%s", static_cast<unsigned>(code_count_), truncated_ ? "+" : "");
    if (code_count_ == 0)
        std::snprintf(detail, sizeof(detail), "Nenhum codigo registrado na ECU");
    else
        std::snprintf(detail, sizeof(detail), "%u atual  |  %u so na memoria%s",
                      static_cast<unsigned>(active), static_cast<unsigned>(stored),
                      truncated_ ? "  |  lista parcial" : "");

    const uint32_t count_color = code_count_ == 0 ? theme.success : active ? theme.error : theme.warning;
    const char *headline = code_count_ == 0 ? "SEM FALHAS" : "FALHAS DETECTADAS";
    uint32_t headline_color = count_color;

    if (clear_state_ == ClearState::SENT) { headline = "APAGANDO..."; headline_color = theme.info; }
    else switch (clear_feedback_)
    {
        case ClearFeedback::CLEARED:      headline = "FALHAS APAGADAS"; headline_color = theme.success; break;
        case ClearFeedback::STILL_ACTIVE: headline = "AINDA ATIVAS";    headline_color = theme.error; break;
        case ClearFeedback::FAILED:       headline = "LIMPEZA FALHOU";  headline_color = theme.error; break;
        case ClearFeedback::NONE: break;
    }

    set_summary(badge, count_color, headline, headline_color, detail);

    char pill[24];
    if (code_count_ == 0) set_pill("ECU OK", theme.success, theme.bg);
    else
    {
        std::snprintf(pill, sizeof(pill), "%u %s", static_cast<unsigned>(code_count_), code_count_ == 1 ? "FALHA" : "FALHAS");
        set_pill(pill, count_color, theme.bg);
    }
}

void DtcScreen::render()
{
    if (!screen_) return;
    const Theme &theme = theme_manager_.get_theme();
    update_clear_button();

    if (view_state_ != ViewState::READY)
    {
        update_pager(false, 0);
        switch (view_state_)
        {
            case ViewState::UNAVAILABLE:
                set_pill("SEM DADOS", theme.surface_alt, theme.text_secondary);
                set_summary("--", theme.surface_alt, "INDISPONIVEL", theme.warning, "Aguardando telemetria do veiculo");
                show_message(LV_SYMBOL_WARNING, "SEM DADOS", "Sem dados da ECU (bloco 0xFC)", theme.warning);
                break;
            case ViewState::READING:
                set_pill("LENDO", theme.info, theme.bg);
                set_summary("..", theme.info, "LENDO...", theme.info, "Consultando a ECU");
                show_message(LV_SYMBOL_REFRESH, "LENDO DTC", "Aguardando resposta da ECU", theme.info);
                break;
            case ViewState::ERROR:
                set_pill("ERRO", theme.error, theme.bg);
                set_summary("!", theme.error, "ERRO DE LEITURA", theme.error, "Dados nao confirmados");
                show_message(LV_SYMBOL_CLOSE, "FALHA NA LEITURA", "Dados nao confirmados", theme.error);
                break;
            case ViewState::READY: break;
        }
        return;
    }

    render_summary(theme);

    if (code_count_ == 0)
    {
        show_message(LV_SYMBOL_OK, "TUDO OK", "ECU sem falhas registradas", theme.success);
        update_pager(false, 0);
        return;
    }

    const std::size_t pages = (code_count_ + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    if (page_ >= pages) page_ = pages - 1;
    for (std::size_t i = 0; i < ROWS_PER_PAGE; ++i)
    {
        const std::size_t index = page_ * ROWS_PER_PAGE + i;
        if (index < code_count_) render_row(rows_[i], entries_[index]);
        else hide_row(rows_[i]);
    }
    update_pager(true, pages);
}

void DtcScreen::next_page()
{
    if (view_state_ != ViewState::READY || code_count_ == 0) return;
    const std::size_t pages = (code_count_ + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    if (page_ + 1 < pages) { ++page_; render(); }
}

void DtcScreen::previous_page()
{
    if (view_state_ != ViewState::READY || page_ == 0) return;
    --page_;
    render();
}

void DtcScreen::previous_clicked(lv_event_t *event)
{
    auto *self = static_cast<DtcScreen *>(lv_event_get_user_data(event));
    if (self) self->previous_page();
}

void DtcScreen::next_clicked(lv_event_t *event)
{
    auto *self = static_cast<DtcScreen *>(lv_event_get_user_data(event));
    if (self) self->next_page();
}

void DtcScreen::clear_clicked(lv_event_t *event)
{
    auto *self = static_cast<DtcScreen *>(lv_event_get_user_data(event));
    if (self) self->on_clear_clicked();
}

void DtcScreen::clear_timer_cb(lv_timer_t *timer)
{
    auto *self = static_cast<DtcScreen *>(lv_timer_get_user_data(timer));
    if (self) self->on_clear_timer();
}

void DtcScreen::apply_theme()
{
    // Theme changes restart the device, so widgets are styled at create();
    // re-render to refresh the state-dependent colours.
    render();
}

void DtcScreen::destroy()
{
    if (!screen_)
        return;
    if (clear_timer_) { lv_timer_delete(clear_timer_); clear_timer_ = nullptr; }
    lv_obj_delete_async(screen_);
    screen_ = status_pill_ = badge_ = badge_label_ = headline_ = detail_ = page_label_ = nullptr;
    previous_button_ = next_button_ = clear_button_ = nullptr;
    previous_button_label_ = next_button_label_ = clear_button_label_ = nullptr;
    rows_ = { };
    // Codes are kept; force a redraw when the page comes back.
    flags_ready_ = false;
    // A pending LIMPAR confirmation does not survive leaving the page.
    if (clear_state_ == ClearState::CONFIRM) clear_state_ = ClearState::IDLE;
}
