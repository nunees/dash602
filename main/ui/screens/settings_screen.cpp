#include "settings_screen.hpp"
#include "screen_ui.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "SETTINGS_SCREEN";

namespace {
constexpr float TANK_STEP_L = 1.0f;
constexpr float CAL_STEP = 0.01f;

lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, int y, int width, int height,
                      const char *caption, lv_event_cb_t cb, void *user, lv_obj_t **label_out = nullptr)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_bg_color(button, lv_color_hex(t.surface_alt), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(t.accent_secondary), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    // A larger invisible hit area: the +/- buttons are small for a finger.
    lv_obj_set_ext_click_area(button, 6);
    CorsairUI::gesture(button);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *label = CorsairUI::label(button, caption, &lv_font_montserrat_12, t.primary, 0, 0);
    lv_obj_center(label);
    if (label_out) *label_out = label;
    return button;
}

void set_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *current = lv_label_get_text(label);
    if (current && std::strcmp(current, text) == 0) return;
    lv_label_set_text(label, text);
}
} // namespace

void SettingsScreen::style_dropdown(lv_obj_t *dropdown)
{
    const Theme &t = theme_.get_theme();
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
    lv_obj_set_style_bg_color(list, lv_color_hex(t.accent), static_cast<lv_style_selector_t>(LV_PART_SELECTED) | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(t.bg), static_cast<lv_style_selector_t>(LV_PART_SELECTED) | LV_STATE_CHECKED);
}

void SettingsScreen::create()
{
    if (screen_ != nullptr)
        return;

    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    if (!screen_)
        return;

    CorsairUI::header(screen_, t, "SETTINGS");
    CorsairUI::card(screen_, t, 8, 32, 304, 156);

    // Rows inside the card (y 32..188): three dropdowns, brightness, tank, calibration.
    CorsairUI::label(screen_, "ESTILO", &lv_font_montserrat_12, t.text_secondary, 16, 39, 76);
    theme_dropdown_ = lv_dropdown_create(screen_);
    // Options come from the palette table, so new themes show up here.
    char options[128] = { };
    for (const auto &entry : CorsairThemePalette::PALETTES) {
        if (options[0]) std::strncat(options, "\n", sizeof(options) - std::strlen(options) - 1);
        std::strncat(options, entry.name, sizeof(options) - std::strlen(options) - 1);
    }
    lv_dropdown_set_options(theme_dropdown_, options);
    lv_obj_set_pos(theme_dropdown_, 102, 34);
    lv_obj_set_size(theme_dropdown_, 134, 25);
    style_dropdown(theme_dropdown_);
    CorsairUI::gesture(theme_dropdown_);

    CorsairUI::label(screen_, "MODO", &lv_font_montserrat_12, t.text_secondary, 16, 66, 76);
    appearance_dropdown_ = lv_dropdown_create(screen_);
    lv_dropdown_set_options(appearance_dropdown_, "ESCURO\nCLARO");
    lv_obj_set_pos(appearance_dropdown_, 102, 61);
    lv_obj_set_size(appearance_dropdown_, 134, 25);
    style_dropdown(appearance_dropdown_);
    CorsairUI::gesture(appearance_dropdown_);

    CorsairUI::label(screen_, "UNIDADES", &lv_font_montserrat_12, t.text_secondary, 16, 93, 76);
    units_dropdown_ = lv_dropdown_create(screen_);
    lv_dropdown_set_options(units_dropdown_, "KM / C / L\nMI / F / GAL");
    lv_obj_set_pos(units_dropdown_, 102, 88);
    lv_obj_set_size(units_dropdown_, 134, 25);
    style_dropdown(units_dropdown_);
    CorsairUI::gesture(units_dropdown_);

    // Page order / visibility (opens a full-screen list).
    make_button(screen_, t, 244, 88, 64, 25, "PAGINAS", on_pages, this);

    // Theme/appearance need a restart (existing screens are not restyled).
    hint_label_ = CorsairUI::label(screen_, "", &lv_font_montserrat_10, t.muted, 244, 42, 64);
    lv_label_set_long_mode(hint_label_, LV_LABEL_LONG_WRAP);

    // Brightness: MANUAL uses the slider; AUTO follows the light sensor and
    // the (disabled) slider just mirrors the live level.
    CorsairUI::label(screen_, "BRILHO", &lv_font_montserrat_12, t.text_secondary, 16, 120, 76);
    brightness_mode_dropdown_ = lv_dropdown_create(screen_);
    lv_dropdown_set_options(brightness_mode_dropdown_, "MANUAL\nAUTO");
    lv_obj_set_pos(brightness_mode_dropdown_, 102, 115);
    lv_obj_set_size(brightness_mode_dropdown_, 78, 25);
    style_dropdown(brightness_mode_dropdown_);
    CorsairUI::gesture(brightness_mode_dropdown_);

    brightness_slider_ = lv_slider_create(screen_);
    lv_obj_set_pos(brightness_slider_, 192, 124);
    lv_obj_set_size(brightness_slider_, 70, 8);
    lv_slider_set_range(brightness_slider_, CorsairSettings::MIN_BRIGHTNESS, 100);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(t.surface_alt), LV_PART_MAIN);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(t.accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(t.accent), LV_PART_KNOB);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(t.muted), static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(t.muted), static_cast<lv_style_selector_t>(LV_PART_KNOB) | LV_STATE_DISABLED);
    lv_obj_set_style_pad_all(brightness_slider_, 5, LV_PART_KNOB);
    lv_obj_set_ext_click_area(brightness_slider_, 10);
    // Swipes that start on the controls are ignored by ScreenManager's
    // Settings guard, so dragging the knob never changes screen.
    brightness_label_ = CorsairUI::label(screen_, "80%", &lv_font_montserrat_12, t.primary, 272, 119, 36);

    void *self = this;
    CorsairUI::label(screen_, "TANQUE", &lv_font_montserrat_12, t.text_secondary, 16, 150, 76);
    lv_obj_t *b = make_button(screen_, t, 101, 144, 26, 20, "-", on_adjust, self);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(static_cast<uintptr_t>(Adjust::TANK_DOWN)));
    tank_label_ = CorsairUI::label(screen_, "46 L", &lv_font_montserrat_12, t.primary, 131, 149, 78);
    lv_obj_set_style_text_align(tank_label_, LV_TEXT_ALIGN_CENTER, 0);
    b = make_button(screen_, t, 210, 144, 26, 20, "+", on_adjust, self);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(static_cast<uintptr_t>(Adjust::TANK_UP)));

    CorsairUI::label(screen_, "CAL. CONS.", &lv_font_montserrat_12, t.text_secondary, 16, 172, 80);
    b = make_button(screen_, t, 101, 166, 26, 20, "-", on_adjust, self);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(static_cast<uintptr_t>(Adjust::CAL_DOWN)));
    calibration_label_ = CorsairUI::label(screen_, "x1.00", &lv_font_montserrat_12, t.primary, 131, 171, 78);
    lv_obj_set_style_text_align(calibration_label_, LV_TEXT_ALIGN_CENTER, 0);
    b = make_button(screen_, t, 210, 166, 26, 20, "+", on_adjust, self);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(static_cast<uintptr_t>(Adjust::CAL_UP)));

    CorsairUI::card(screen_, t, 8, 192, 304, 41);
    sd_label_ = CorsairUI::label(screen_, "SD: --", &lv_font_montserrat_12, t.muted, 16, 196, 182);
    fw_label_ = CorsairUI::label(screen_, "FW: --", &lv_font_montserrat_12, t.text_secondary, 16, 214, 182);
    save_button_ = make_button(screen_, t, 204, 196, 100, 32, "SALVAR", on_save, self, &save_label_);

    // Populate values before installing callbacks: no initialization events.
    refresh();
    render_info();
    render_save_state();
    lv_obj_add_event_cb(theme_dropdown_, on_change, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(appearance_dropdown_, on_change, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(units_dropdown_, on_change, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(brightness_mode_dropdown_, on_change, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(brightness_slider_, on_change, LV_EVENT_VALUE_CHANGED, this);
    level_timer_ = lv_timer_create(on_level_timer, 400, this);

    DBG_LOGI(TAG, "Settings screen created");
}

bool SettingsScreen::equal(const CorsairSettings &a, const CorsairSettings &b)
{
    return a.theme == b.theme && a.appearance == b.appearance && a.units == b.units &&
           a.brightness_percent == b.brightness_percent && a.brightness_mode == b.brightness_mode &&
           std::fabs(a.tank_capacity_liters - b.tank_capacity_liters) < 0.05f &&
           std::fabs(a.consumption_calibration - b.consumption_calibration) < 0.005f &&
           a.same_pages(b);
}

void SettingsScreen::set_config(const CorsairSettings &settings)
{
    config_ = settings;
    config_.sanitize();
    saved_ = config_;
    save_state_ = SaveState::CLEAN;
    refresh();
    render_save_state();
}

void SettingsScreen::set_save_callback(SaveCallback callback, void *context)
{
    save_callback_ = callback;
    save_context_ = context;
}

void SettingsScreen::set_brightness_callback(BrightnessCallback callback, void *context)
{
    brightness_callback_ = callback;
    brightness_context_ = context;
}

void SettingsScreen::set_brightness_level_provider(LevelProvider provider, void *context, bool sensor_available)
{
    level_provider_ = provider;
    level_context_ = context;
    sensor_available_ = sensor_available;
    refresh();
}

void SettingsScreen::refresh()
{
    if (!screen_)
        return;
    lv_dropdown_set_selected(theme_dropdown_, static_cast<uint32_t>(config_.theme));
    lv_dropdown_set_selected(appearance_dropdown_, config_.appearance == CorsairSettings::Appearance::LIGHT ? 1 : 0);
    lv_dropdown_set_selected(units_dropdown_, config_.units == CorsairSettings::Units::IMPERIAL ? 1 : 0);
    render_brightness();

    char text[32];
    std::snprintf(text, sizeof(text), "%.0f L", static_cast<double>(config_.tank_capacity_liters));
    set_text(tank_label_, text);
    std::snprintf(text, sizeof(text), "x%.2f", static_cast<double>(config_.consumption_calibration));
    set_text(calibration_label_, text);

    set_text(hint_label_, config_.same_look(saved_) ? "" : "reinicia ao salvar");
}

void SettingsScreen::render_brightness()
{
    if (!screen_)
        return;
    const bool auto_mode = sensor_available_ && config_.brightness_mode == CorsairSettings::BrightnessMode::AUTO;
    lv_dropdown_set_selected(brightness_mode_dropdown_, auto_mode ? 1 : 0);
    if (sensor_available_) lv_obj_remove_state(brightness_mode_dropdown_, LV_STATE_DISABLED);
    else lv_obj_add_state(brightness_mode_dropdown_, LV_STATE_DISABLED);

    uint8_t shown = config_.brightness_percent;
    if (auto_mode) {
        lv_obj_add_state(brightness_slider_, LV_STATE_DISABLED);
        if (level_provider_)
            shown = level_provider_(level_context_);
    } else {
        lv_obj_remove_state(brightness_slider_, LV_STATE_DISABLED);
    }
    if (lv_slider_get_value(brightness_slider_) != shown)
        lv_slider_set_value(brightness_slider_, shown, LV_ANIM_OFF);

    char text[8];
    std::snprintf(text, sizeof(text), "%u%%", static_cast<unsigned>(shown));
    set_text(brightness_label_, text);
    lv_obj_set_style_text_color(brightness_label_, lv_color_hex(auto_mode ? theme_.get_theme().accent : theme_.get_theme().primary), 0);
}

// Keeps the slider in step with the light sensor while AUTO is selected.
void SettingsScreen::on_level_timer(lv_timer_t *timer)
{
    auto *self = static_cast<SettingsScreen *>(lv_timer_get_user_data(timer));
    if (!self || !self->screen_ || lv_screen_active() != self->screen_)
        return;
    if (self->config_.brightness_mode == CorsairSettings::BrightnessMode::AUTO)
        self->render_brightness();
}

void SettingsScreen::render_info()
{
    char text[72];
    if (sd_label_) {
        std::snprintf(text, sizeof(text), "SD: %s%s%s", sd_mounted_ ? "OK" : "AUSENTE",
                      sd_message_[0] ? " / " : "", sd_message_);
        set_text(sd_label_, text);
        lv_obj_set_style_text_color(sd_label_, lv_color_hex(sd_mounted_ ? theme_.get_theme().success : theme_.get_theme().muted), 0);
    }
    if (fw_label_) {
        std::snprintf(text, sizeof(text), "FW: %s", firmware_[0] ? firmware_ : "--");
        set_text(fw_label_, text);
    }
}

void SettingsScreen::render_save_state()
{
    if (!save_button_ || !save_label_)
        return;
    const Theme &t = theme_.get_theme();
    const char *caption = "SALVAR";
    uint32_t bg = t.surface_alt, fg = t.muted;
    switch (save_state_) {
        case SaveState::CLEAN:      caption = "SALVO";       bg = t.surface_alt; fg = t.muted; break;
        case SaveState::DIRTY:      caption = "SALVAR";      bg = t.accent;      fg = t.bg; break;
        case SaveState::SAVED:      caption = "SALVO";       bg = t.surface_alt; fg = t.success; break;
        case SaveState::FAILED:     caption = "ERRO";        bg = t.error;       fg = t.bg; break;
        case SaveState::RESTARTING: caption = "REINICIANDO"; bg = t.surface_alt; fg = t.warning; break;
    }
    set_text(save_label_, caption);
    lv_obj_set_style_bg_color(save_button_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(save_label_, lv_color_hex(fg), 0);
}

void SettingsScreen::mark_dirty()
{
    if (save_state_ == SaveState::RESTARTING) return;
    save_state_ = equal(config_, saved_) ? SaveState::CLEAN : SaveState::DIRTY;
    refresh();
    render_save_state();
}

void SettingsScreen::on_change(lv_event_t *event)
{
    auto *self = static_cast<SettingsScreen *>(lv_event_get_user_data(event));
    if (!self)
        return;
    const uint8_t previous_brightness = self->config_.brightness_percent;
    const auto previous_mode = self->config_.brightness_mode;
    self->config_.theme = static_cast<CorsairSettings::ThemeMode>(lv_dropdown_get_selected(self->theme_dropdown_));
    self->config_.sanitize();
    self->config_.appearance = lv_dropdown_get_selected(self->appearance_dropdown_) == 1 ? CorsairSettings::Appearance::LIGHT : CorsairSettings::Appearance::DARK;
    self->config_.units = lv_dropdown_get_selected(self->units_dropdown_) == 1 ? CorsairSettings::Units::IMPERIAL : CorsairSettings::Units::METRIC;
    self->config_.brightness_mode = lv_dropdown_get_selected(self->brightness_mode_dropdown_) == 1 ? CorsairSettings::BrightnessMode::AUTO : CorsairSettings::BrightnessMode::MANUAL;
    // In AUTO the slider only mirrors the live level; keep the manual value.
    if (self->config_.brightness_mode == CorsairSettings::BrightnessMode::MANUAL)
        self->config_.brightness_percent = static_cast<uint8_t>(lv_slider_get_value(self->brightness_slider_));

    const bool brightness_changed = self->config_.brightness_percent != previous_brightness ||
                                    self->config_.brightness_mode != previous_mode;
    if (brightness_changed && self->brightness_callback_)
        self->brightness_callback_(self->config_.brightness_mode == CorsairSettings::BrightnessMode::AUTO,
                                   self->config_.brightness_percent, self->brightness_context_);
    self->mark_dirty();
}

void SettingsScreen::on_adjust(lv_event_t *event)
{
    auto *self = static_cast<SettingsScreen *>(lv_event_get_user_data(event));
    auto *button = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!self || !button)
        return;
    const auto which = static_cast<Adjust>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(button)));
    CorsairSettings &c = self->config_;
    switch (which) {
        case Adjust::TANK_DOWN: c.tank_capacity_liters -= TANK_STEP_L; break;
        case Adjust::TANK_UP:   c.tank_capacity_liters += TANK_STEP_L; break;
        // Rounded to the step so repeated taps never drift (0.99999...).
        case Adjust::CAL_DOWN:  c.consumption_calibration = std::round((c.consumption_calibration - CAL_STEP) * 100.0f) / 100.0f; break;
        case Adjust::CAL_UP:    c.consumption_calibration = std::round((c.consumption_calibration + CAL_STEP) * 100.0f) / 100.0f; break;
        default: return;
    }
    c.sanitize();
    self->mark_dirty();
}

void SettingsScreen::on_pages(lv_event_t *event)
{
    auto *self = static_cast<SettingsScreen *>(lv_event_get_user_data(event));
    if (!self || !self->screen_ || self->pages_panel_.is_open() || self->save_state_ == SaveState::RESTARTING)
        return;
    self->pages_panel_.open(self->screen_, self->theme_.get_theme(), self->config_.page_order,
                            self->config_.hidden_pages, self->config_.resume_last_page,
                            self->config_.dashboard_style == CorsairSettings::DashboardStyle::RACE, on_pages_done, self);
}

// Applied on SALVAR, like every other setting.
void SettingsScreen::on_pages_done(const PageLayout::Order &order, uint16_t hidden, bool resume_last,
                                   bool race_dashboard, void *context)
{
    auto *self = static_cast<SettingsScreen *>(context);
    if (!self)
        return;
    self->config_.page_order = order;
    self->config_.hidden_pages = hidden;
    self->config_.resume_last_page = resume_last;
    self->config_.dashboard_style = race_dashboard ? CorsairSettings::DashboardStyle::RACE
                                                   : CorsairSettings::DashboardStyle::CLASSIC;
    self->config_.sanitize();
    self->mark_dirty();
}

void SettingsScreen::on_save(lv_event_t *event)
{
    auto *self = static_cast<SettingsScreen *>(lv_event_get_user_data(event));
    if (!self || self->save_state_ == SaveState::RESTARTING)
        return;
    if (self->save_state_ == SaveState::CLEAN || self->save_state_ == SaveState::SAVED)
        return; // nothing to save
    if (!self->save_callback_) {
        ESP_LOGW(TAG, "No save callback installed");
        self->save_state_ = SaveState::FAILED;
        self->render_save_state();
        return;
    }

    switch (self->save_callback_(self->config_, self->save_context_)) {
        case SaveResult::SAVED:
            self->saved_ = self->config_;
            self->save_state_ = SaveState::SAVED;
            break;
        case SaveResult::RESTARTING:
            self->saved_ = self->config_;
            self->save_state_ = SaveState::RESTARTING;
            break;
        case SaveResult::FAILED:
        default:
            self->save_state_ = SaveState::FAILED;
            break;
    }
    self->refresh();
    self->render_save_state();
}

void SettingsScreen::set_sd_status(bool mounted, const char *message)
{
    sd_mounted_ = mounted;
    std::snprintf(sd_message_, sizeof(sd_message_), "%s", message ? message : "");
    render_info();
}

void SettingsScreen::set_firmware_version(const char *version)
{
    std::snprintf(firmware_, sizeof(firmware_), "%s", version ? version : "");
    render_info();
}

void SettingsScreen::destroy()
{
    if (!screen_)
        return;
    if (level_timer_) { lv_timer_delete(level_timer_); level_timer_ = nullptr; }
    pages_panel_.forget(); // deleted with the screen
    lv_obj_delete_async(screen_);
    screen_ = theme_dropdown_ = appearance_dropdown_ = units_dropdown_ = nullptr;
    brightness_mode_dropdown_ = brightness_slider_ = brightness_label_ = nullptr;
    tank_label_ = calibration_label_ = sd_label_ = fw_label_ = nullptr;
    save_button_ = save_label_ = hint_label_ = nullptr;
}
