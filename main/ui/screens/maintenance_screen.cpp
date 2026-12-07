#include "maintenance_screen.hpp"
#include "screen_ui.hpp"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "MAINTENANCE_SCREEN";

namespace {
constexpr lv_coord_t LIST_Y = 70;
constexpr lv_coord_t ROW_H = 32;
constexpr lv_coord_t ROW_GAP = 4;

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (current && std::strcmp(current, text) == 0) return;
    lv_label_set_text(label, text);
}

// 123456 -> "123.456" (pt-BR thousands separator).
void group_km(char *out, std::size_t size, uint64_t value)
{
    char digits[24];
    std::snprintf(digits, sizeof(digits), "%" PRIu64, value);
    const std::size_t n = std::strlen(digits);
    std::size_t o = 0;
    for (std::size_t i = 0; i < n && o + 1 < size; ++i)
    {
        if (i > 0 && (n - i) % 3 == 0 && o + 2 < size)
            out[o++] = '.';
        out[o++] = digits[i];
    }
    out[o] = '\0';
}

lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, int y, int width, int height,
                      const char *caption, lv_event_cb_t cb, void *user, lv_obj_t **label_out = nullptr,
                      uint32_t bg = 0xFFFFFFFF, uint32_t fg = 0xFFFFFFFF)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_bg_color(button, lv_color_hex(bg == 0xFFFFFFFF ? t.surface_alt : bg), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(t.accent_secondary), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *label = UiFactory::create_label(button, caption, &lv_font_montserrat_12, fg == 0xFFFFFFFF ? t.primary : fg);
    lv_obj_center(label);
    if (label_out) *label_out = label;
    return button;
}

// A value the user taps to edit: framed like an input field.
lv_obj_t *make_value_field(lv_obj_t *parent, const Theme &t, int x, int y, int width,
                           lv_event_cb_t cb, void *user, lv_obj_t **label_out)
{
    lv_obj_t *field = make_button(parent, t, x, y, width, 26, "", cb, user, label_out);
    lv_obj_set_style_border_color(field, lv_color_hex(t.border), 0);
    lv_obj_set_style_border_width(field, 1, 0);
    lv_obj_align(*label_out, LV_ALIGN_LEFT_MID, 2, 0);
    return field;
}

void style_dropdown(lv_obj_t *dropdown, const Theme &t)
{
    lv_obj_set_style_bg_color(dropdown, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_border_color(dropdown, lv_color_hex(t.border), 0);
    lv_obj_set_style_border_width(dropdown, 1, 0);
    lv_obj_set_style_radius(dropdown, 6, 0);
    lv_obj_set_style_text_color(dropdown, lv_color_hex(t.primary), 0);
    lv_obj_set_style_text_font(dropdown, &lv_font_montserrat_12, 0);
    lv_obj_set_style_pad_ver(dropdown, 6, 0);
    lv_obj_set_style_shadow_width(dropdown, 0, 0);
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    if (!list) return;
    lv_obj_set_style_bg_color(list, lv_color_hex(t.surface), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(t.accent), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(t.primary), 0);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_12, 0);
    lv_obj_set_style_max_height(list, 180, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(t.accent), static_cast<lv_style_selector_t>(LV_PART_SELECTED) | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(t.bg), static_cast<lv_style_selector_t>(LV_PART_SELECTED) | LV_STATE_CHECKED);
}
} // namespace

// =========================================================
// Lifecycle
// =========================================================

void MaintenanceScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "MANUTENCAO");

    // ---- Odometer -----------------------------------------------------------
    CorsairUI::card(screen_, t, 8, 32, 304, 32);
    CorsairUI::label(screen_, "ODOMETRO", &lv_font_montserrat_12, t.text_secondary, 16, 41);
    odometer_label_ = CorsairUI::label(screen_, "--", &lv_font_montserrat_16, t.primary, 96, 39, 128);
    make_button(screen_, t, 232, 36, 74, 24, "AJUSTAR", on_adjust_odometer, this);

    // ---- Items ----------------------------------------------------------------
    for (std::size_t i = 0; i < ROWS; ++i)
    {
        Row &row = rows_[i];
        row.card = CorsairUI::card(screen_, t, 8, LIST_Y + static_cast<int>(i) * (ROW_H + ROW_GAP), 304, ROW_H);
        lv_obj_add_flag(row.card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(row.card, lv_color_hex(t.surface_alt), LV_STATE_PRESSED);
        lv_obj_set_user_data(row.card, reinterpret_cast<void *>(i));
        lv_obj_add_event_cb(row.card, on_row, LV_EVENT_CLICKED, this);
        row.name = CorsairUI::label(row.card, "", &lv_font_montserrat_12, t.primary, 8, 3, 150);
        row.status = CorsairUI::label(row.card, "", &lv_font_montserrat_12, t.text_secondary, 158, 3, 138);
        lv_obj_set_style_text_align(row.status, LV_TEXT_ALIGN_RIGHT, 0);
        row.bar = lv_bar_create(row.card);
        lv_obj_remove_flag(row.bar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(row.bar, 8, 22);
        lv_obj_set_size(row.bar, 286, 4);
        lv_bar_set_range(row.bar, 0, 100);
        lv_obj_set_style_bg_color(row.bar, lv_color_hex(t.surface_alt), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(row.bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(row.bar, 2, LV_PART_MAIN);
        lv_obj_set_style_radius(row.bar, 2, LV_PART_INDICATOR);
        CorsairUI::gesture(row.bar);
    }

    empty_label_ = CorsairUI::label(screen_, "Nenhum item agendado.\nToque em + ADICIONAR.",
                                    &lv_font_montserrat_14, t.muted, 8, 116, 304);
    lv_obj_set_style_text_align(empty_label_, LV_TEXT_ALIGN_CENTER, 0);

    // ---- Paging / add ------------------------------------------------------------
    prev_button_ = make_button(screen_, t, 8, 212, 36, 24, LV_SYMBOL_LEFT, on_page, this);
    lv_obj_set_user_data(prev_button_, reinterpret_cast<void *>(static_cast<intptr_t>(-1)));
    page_label_ = CorsairUI::label(screen_, "1/1", &lv_font_montserrat_12, t.text_secondary, 46, 217, 44);
    lv_obj_set_style_text_align(page_label_, LV_TEXT_ALIGN_CENTER, 0);
    next_button_ = make_button(screen_, t, 92, 212, 36, 24, LV_SYMBOL_RIGHT, on_page, this);
    lv_obj_set_user_data(next_button_, reinterpret_cast<void *>(static_cast<intptr_t>(1)));
    add_button_ = make_button(screen_, t, 192, 212, 120, 24, LV_SYMBOL_PLUS " ADICIONAR", on_add, this,
                              nullptr, t.accent, t.bg);

    has_data_ = false;
    reload();
    DBG_LOGI(TAG, "Maintenance screen created");
}

void MaintenanceScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_); // editor, keypad and dropdown list included
    screen_ = odometer_label_ = empty_label_ = page_label_ = nullptr;
    prev_button_ = next_button_ = add_button_ = nullptr;
    rows_ = { };
    editor_ = kind_dropdown_ = interval_label_ = last_label_ = next_label_ = nullptr;
    delete_button_ = delete_label_ = error_label_ = nullptr;
    pad_.forget();
    keypad_field_ = Field::NONE;
    edit_slot_ = Maintenance::MAX_ITEMS;
    has_data_ = false;
}

void MaintenanceScreen::update(const MaintenanceService::Snapshot &s)
{
    if (!screen_)
        return;
    if (has_data_ && s.version == data_.version && s.odometer_km == data_.odometer_km &&
        s.odometer_set == data_.odometer_set)
        return;
    data_ = s;
    has_data_ = true;
    render_all();
}

// After an edit: show the result now instead of on the next refresh tick.
void MaintenanceScreen::reload()
{
    if (!service_)
        return;
    data_ = service_->snapshot();
    has_data_ = true;
    render_all();
}

// =========================================================
// List
// =========================================================

void MaintenanceScreen::render_all()
{
    render_odometer();
    render_list();
    if (editor_)
        render_editor();
}

void MaintenanceScreen::render_odometer()
{
    if (!odometer_label_)
        return;
    const Theme &t = theme_.get_theme();
    if (!data_.odometer_set)
    {
        set_text(odometer_label_, "ajuste");
        lv_obj_set_style_text_color(odometer_label_, lv_color_hex(t.attention), 0);
        return;
    }
    char km[16];
    char text[24];
    group_km(km, sizeof(km), data_.odometer_km);
    std::snprintf(text, sizeof(text), "%s km", km);
    set_text(odometer_label_, text);
    lv_obj_set_style_text_color(odometer_label_, lv_color_hex(t.primary), 0);
}

void MaintenanceScreen::render_list()
{
    if (!screen_)
        return;

    // Used slots, most urgent (least remaining distance) first.
    order_count_ = 0;
    for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
        if (data_.items[i].used)
            order_[order_count_++] = static_cast<uint8_t>(i);
    const uint32_t odometer = data_.odometer_km;
    std::stable_sort(order_.begin(), order_.begin() + order_count_, [&](uint8_t a, uint8_t b) {
        return Maintenance::evaluate(data_.items[a], odometer).remaining_km <
               Maintenance::evaluate(data_.items[b], odometer).remaining_km;
    });

    const std::size_t pages = std::max<std::size_t>(1, (order_count_ + ROWS - 1) / ROWS);
    page_ = std::min(page_, pages - 1);

    for (std::size_t r = 0; r < ROWS; ++r)
    {
        const std::size_t index = page_ * ROWS + r;
        if (index < order_count_)
        {
            lv_obj_remove_flag(rows_[r].card, LV_OBJ_FLAG_HIDDEN);
            render_row(rows_[r], data_.items[order_[index]]);
        }
        else
            lv_obj_add_flag(rows_[r].card, LV_OBJ_FLAG_HIDDEN);
    }

    if (order_count_ == 0) lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);

    char text[24];
    std::snprintf(text, sizeof(text), "%u/%u", static_cast<unsigned>(page_ + 1), static_cast<unsigned>(pages));
    set_text(page_label_, text);
    if (pages > 1)
    {
        lv_obj_remove_flag(prev_button_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(next_button_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(page_label_, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(prev_button_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(next_button_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(page_label_, LV_OBJ_FLAG_HIDDEN);
    }

    if (order_count_ >= Maintenance::MAX_ITEMS) lv_obj_add_state(add_button_, LV_STATE_DISABLED);
    else lv_obj_remove_state(add_button_, LV_STATE_DISABLED);
}

void MaintenanceScreen::render_row(const Row &row, const Maintenance::Item &item)
{
    const Theme &t = theme_.get_theme();
    const Maintenance::Status s = Maintenance::evaluate(item, data_.odometer_km);
    set_text(row.name, Maintenance::name(item.kind));

    char km[16];
    char text[32];
    group_km(km, sizeof(km), static_cast<uint64_t>(s.remaining_km < 0 ? -s.remaining_km : s.remaining_km));
    uint32_t text_color = t.text_secondary;
    uint32_t bar_color = t.success;
    switch (s.state)
    {
        case Maintenance::State::OVERDUE:
            std::snprintf(text, sizeof(text), "vencido +%s km", km);
            text_color = bar_color = t.error;
            break;
        case Maintenance::State::DUE_SOON:
            std::snprintf(text, sizeof(text), "faltam %s km", km);
            text_color = bar_color = t.attention;
            break;
        case Maintenance::State::OK:
        default:
            std::snprintf(text, sizeof(text), "faltam %s km", km);
            break;
    }
    set_text(row.status, text);
    lv_obj_set_style_text_color(row.status, lv_color_hex(text_color), 0);
    lv_bar_set_value(row.bar, static_cast<int32_t>(s.used_ratio * 100.0f + 0.5f), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(row.bar, lv_color_hex(bar_color), LV_PART_INDICATOR);
}

// =========================================================
// Editor
// =========================================================

lv_obj_t *MaintenanceScreen::panel()
{
    // Full-screen and clickable without EVENT_BUBBLE: absorbs every touch,
    // so the page-swipe handler on the screen never sees them.
    const Theme &t = theme_.get_theme();
    lv_obj_t *p = lv_obj_create(screen_);
    lv_obj_remove_style_all(p);
    lv_obj_set_pos(p, 0, 0);
    lv_obj_set_size(p, 320, 240);
    lv_obj_set_style_bg_color(p, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    return p;
}

void MaintenanceScreen::open_editor(std::size_t slot, bool is_new)
{
    if (!screen_ || editor_ || slot >= Maintenance::MAX_ITEMS)
        return;
    edit_slot_ = slot;
    edit_is_new_ = is_new;
    if (is_new)
    {
        draft_ = Maintenance::Item { };
        draft_.used = true;
        draft_.kind = Maintenance::Kind::ENGINE_OIL;
        draft_.interval_km = Maintenance::default_interval_km(draft_.kind);
        draft_.last_service_km = data_.odometer_km; // most likely "just done"
    }
    else
        draft_ = data_.items[slot];
    delete_armed_at_ = 0;

    const Theme &t = theme_.get_theme();
    editor_ = panel();
    // Leave the top-left HeaderStatus icons uncovered by text.
    lv_obj_t *title = UiFactory::create_label(editor_, is_new ? "NOVO ITEM" : "EDITAR ITEM", &lv_font_montserrat_14, t.accent);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -10, 7);

    lv_obj_set_pos(UiFactory::create_label(editor_, "ITEM", &lv_font_montserrat_12, t.text_secondary), 12, 41);
    // LVGL puts the option list on the screen itself. Created after the
    // navigation pass in ScreenManager::show(), so the list keeps scrolling.
    kind_dropdown_ = lv_dropdown_create(editor_);
    lv_dropdown_set_options_static(kind_dropdown_, Maintenance::kind_options());
    lv_obj_set_pos(kind_dropdown_, 112, 34);
    lv_obj_set_size(kind_dropdown_, 196, 26);
    style_dropdown(kind_dropdown_, t);
    lv_dropdown_set_selected(kind_dropdown_, static_cast<uint32_t>(draft_.kind));
    lv_obj_add_event_cb(kind_dropdown_, on_kind, LV_EVENT_VALUE_CHANGED, this);

    lv_obj_set_pos(UiFactory::create_label(editor_, "INTERVALO", &lv_font_montserrat_12, t.text_secondary), 12, 73);
    make_value_field(editor_, t, 112, 66, 196, on_edit_interval, this, &interval_label_);

    lv_obj_set_pos(UiFactory::create_label(editor_, "ULTIMA TROCA", &lv_font_montserrat_12, t.text_secondary), 12, 105);
    make_value_field(editor_, t, 112, 98, 126, on_edit_last, this, &last_label_);
    make_button(editor_, t, 244, 98, 64, 26, "ATUAL", on_last_now, this);

    next_label_ = UiFactory::create_label(editor_, "", &lv_font_montserrat_12, t.text_secondary);
    lv_obj_set_pos(next_label_, 12, 136);
    lv_obj_set_width(next_label_, 296);

    error_label_ = UiFactory::create_label(editor_, "", &lv_font_montserrat_12, t.error);
    lv_obj_set_pos(error_label_, 12, 176);

    if (!is_new)
        delete_button_ = make_button(editor_, t, 8, 200, 96, 32, "EXCLUIR", on_delete, this, &delete_label_);
    make_button(editor_, t, 112, 200, 96, 32, "CANCELAR", on_cancel, this);
    make_button(editor_, t, 216, 200, 96, 32, "SALVAR", on_save, this, nullptr, t.accent, t.bg);

    render_editor();
}

void MaintenanceScreen::close_editor()
{
    pad_.close();
    if (editor_)
        lv_obj_delete(editor_); // the dropdown takes its list with it
    editor_ = kind_dropdown_ = interval_label_ = last_label_ = next_label_ = nullptr;
    delete_button_ = delete_label_ = error_label_ = nullptr;
    edit_slot_ = Maintenance::MAX_ITEMS;
}

void MaintenanceScreen::render_editor()
{
    if (!editor_)
        return;
    char km[16];
    char text[64];
    group_km(km, sizeof(km), draft_.interval_km);
    std::snprintf(text, sizeof(text), "%s km", km);
    set_text(interval_label_, text);
    group_km(km, sizeof(km), draft_.last_service_km);
    std::snprintf(text, sizeof(text), "%s km", km);
    set_text(last_label_, text);

    const Maintenance::Status s = Maintenance::evaluate(draft_, data_.odometer_km);
    char due[16];
    group_km(due, sizeof(due), s.due_km);
    group_km(km, sizeof(km), static_cast<uint64_t>(s.remaining_km < 0 ? -s.remaining_km : s.remaining_km));
    if (s.state == Maintenance::State::OVERDUE)
        std::snprintf(text, sizeof(text), "Proxima: %s km (vencido +%s km)", due, km);
    else
        std::snprintf(text, sizeof(text), "Proxima: %s km (faltam %s km)", due, km);
    set_text(next_label_, text);
    const Theme &t = theme_.get_theme();
    lv_obj_set_style_text_color(next_label_, lv_color_hex(
        s.state == Maintenance::State::OVERDUE ? t.error :
        s.state == Maintenance::State::DUE_SOON ? t.attention : t.text_secondary), 0);
}

void MaintenanceScreen::render_delete()
{
    if (!delete_button_)
        return;
    const Theme &t = theme_.get_theme();
    const bool armed = delete_armed_at_ != 0 && lv_tick_elaps(delete_armed_at_) < DELETE_CONFIRM_MS;
    set_text(delete_label_, armed ? "CONFIRMAR?" : "EXCLUIR");
    lv_obj_set_style_bg_color(delete_button_, lv_color_hex(armed ? t.error : t.surface_alt), 0);
    lv_obj_set_style_text_color(delete_label_, lv_color_hex(armed ? t.bg : t.error), 0);
}

// =========================================================
// Keypad
// =========================================================

void MaintenanceScreen::open_keypad(Field field, uint32_t value)
{
    if (!screen_ || pad_.is_open())
        return;
    keypad_field_ = field;
    NumberPad::Spec spec;
    spec.unit = "km";
    spec.integer_digits = Maintenance::MAX_KM_DIGITS;
    switch (field)
    {
        case Field::ODOMETER:     spec.title = "ODOMETRO ATUAL";     spec.hint = "ate 999.999 km"; break;
        case Field::INTERVAL:     spec.title = "INTERVALO";          spec.hint = "100 a 300.000 km"; break;
        case Field::LAST_SERVICE: spec.title = "KM DA ULTIMA TROCA"; spec.hint = "ate 999.999 km"; break;
        case Field::NONE:
        default: return;
    }
    pad_.open(screen_, theme_.get_theme(), spec, value, on_pad_submit, this);
}

bool MaintenanceScreen::on_pad_submit(double value, void *context)
{
    auto *self = static_cast<MaintenanceScreen *>(context);
    if (!self || !std::isfinite(value) || value < 0.0 || value > Maintenance::MAX_KM)
        return false;
    return self->apply_keypad(static_cast<uint32_t>(value));
}

// Returns false (keypad stays open, hint turns red) when out of range.
bool MaintenanceScreen::apply_keypad(uint32_t value)
{
    switch (keypad_field_)
    {
        case Field::ODOMETER:
            if (!service_ || !service_->set_odometer(value))
                ESP_LOGE(TAG, "Could not set the odometer");
            reload();
            return true;
        case Field::INTERVAL:
            if (value < Maintenance::MIN_INTERVAL_KM || value > Maintenance::MAX_INTERVAL_KM)
                return false;
            draft_.interval_km = value;
            render_editor();
            return true;
        case Field::LAST_SERVICE:
            draft_.last_service_km = value;
            render_editor();
            return true;
        case Field::NONE:
        default:
            return true;
    }
}

// =========================================================
// Events (LVGL task, lock held)
// =========================================================

void MaintenanceScreen::on_row(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    // screen_ is null when this touch was a swipe that already left the page.
    if (!self || !self->screen_ || self->editor_)
        return;
    auto *card = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    const auto row = reinterpret_cast<std::size_t>(lv_obj_get_user_data(card));
    const std::size_t index = self->page_ * ROWS + row;
    if (index < self->order_count_)
        self->open_editor(self->order_[index], false);
}

void MaintenanceScreen::on_page(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->screen_)
        return;
    auto *button = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    const auto step = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
    const std::size_t pages = std::max<std::size_t>(1, (self->order_count_ + ROWS - 1) / ROWS);
    self->page_ = step < 0 ? (self->page_ + pages - 1) % pages : (self->page_ + 1) % pages;
    self->render_list();
}

void MaintenanceScreen::on_add(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->screen_ || !self->service_)
        return;
    const std::size_t slot = self->service_->free_slot();
    if (slot < Maintenance::MAX_ITEMS)
        self->open_editor(slot, true);
}

void MaintenanceScreen::on_adjust_odometer(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->screen_ || self->editor_)
        return;
    self->open_keypad(Field::ODOMETER, self->data_.odometer_set ? self->data_.odometer_km : 0);
}

void MaintenanceScreen::on_kind(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->kind_dropdown_)
        return;
    const auto kind = static_cast<Maintenance::Kind>(lv_dropdown_get_selected(self->kind_dropdown_));
    if (kind == self->draft_.kind)
        return;
    self->draft_.kind = kind;
    self->draft_.interval_km = Maintenance::default_interval_km(kind);
    self->render_editor();
}

void MaintenanceScreen::on_edit_interval(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (self && self->editor_)
        self->open_keypad(Field::INTERVAL, self->draft_.interval_km);
}

void MaintenanceScreen::on_edit_last(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (self && self->editor_)
        self->open_keypad(Field::LAST_SERVICE, self->draft_.last_service_km);
}

void MaintenanceScreen::on_last_now(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->editor_)
        return;
    self->draft_.last_service_km = self->data_.odometer_km;
    self->render_editor();
}

void MaintenanceScreen::on_save(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->editor_ || !self->service_)
        return;
    if (!self->service_->save_item(self->edit_slot_, self->draft_))
    {
        set_text(self->error_label_, "Falha ao salvar");
        return;
    }
    self->close_editor();
    self->reload();
}

void MaintenanceScreen::on_cancel(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (self)
        self->close_editor();
}

void MaintenanceScreen::on_delete(lv_event_t *event)
{
    auto *self = static_cast<MaintenanceScreen *>(lv_event_get_user_data(event));
    if (!self || !self->editor_ || !self->service_ || self->edit_is_new_)
        return;
    // First tap arms, a second one within DELETE_CONFIRM_MS deletes.
    if (self->delete_armed_at_ == 0 || lv_tick_elaps(self->delete_armed_at_) >= DELETE_CONFIRM_MS)
    {
        self->delete_armed_at_ = lv_tick_get();
        if (self->delete_armed_at_ == 0) self->delete_armed_at_ = 1;
        self->render_delete();
        return;
    }
    if (!self->service_->remove_item(self->edit_slot_))
    {
        set_text(self->error_label_, "Falha ao excluir");
        return;
    }
    self->close_editor();
    self->reload();
}
