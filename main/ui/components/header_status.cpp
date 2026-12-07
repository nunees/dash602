#include "header_status.hpp"

namespace {
constexpr lv_coord_t ICON_SIZE = 18;
constexpr lv_coord_t ICON_GAP = 6;
constexpr uint32_t FAN_SPIN_MS = 900;

lv_obj_t *make_icon(lv_obj_t *parent, const char *symbol, lv_coord_t x, uint32_t color)
{
    lv_obj_t *icon = lv_label_create(parent);
    lv_label_set_text(icon, symbol);
    lv_obj_set_size(icon, ICON_SIZE, ICON_SIZE);
    lv_obj_set_pos(icon, x, 0);
    lv_obj_set_style_text_font(icon, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(icon, 2, 0);
    lv_obj_set_style_text_color(icon, lv_color_hex(color), 0);
    lv_obj_set_style_radius(icon, LV_RADIUS_CIRCLE, 0);
    // Rotate around the centre (used by the fan spin).
    lv_obj_set_style_transform_pivot_x(icon, ICON_SIZE / 2, 0);
    lv_obj_set_style_transform_pivot_y(icon, ICON_SIZE / 2, 0);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    return icon;
}

void spin_exec(void *obj, int32_t value)
{
    lv_obj_set_style_transform_rotation(static_cast<lv_obj_t *>(obj), value, 0);
}

void set_icon(lv_obj_t *icon, bool active, uint32_t active_color, uint32_t idle_color, lv_opa_t idle_opa)
{
    lv_obj_set_style_text_color(icon, lv_color_hex(active ? active_color : idle_color), 0);
    lv_obj_set_style_text_opa(icon, active ? static_cast<lv_opa_t>(LV_OPA_COVER) : idle_opa, 0);
}
} // namespace

void HeaderStatus::create(const Theme &theme)
{
    if (root_)
        return;

    // Transparent, non-clickable container: touches fall through to the
    // screen underneath, so swipe navigation keeps working.
    root_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, X, Y);
    lv_obj_set_size(root_, 4 * ICON_SIZE + 3 * ICON_GAP, ICON_SIZE);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    // Children are hit-tested inside the parent's click area: let the REC
    // icon's enlarged touch area reach past this 18 px tall row.
    lv_obj_set_ext_click_area(root_, 8);

    fan_ = make_icon(root_, LV_SYMBOL_REFRESH, 0, theme.muted);
    pump_ = make_icon(root_, LV_SYMBOL_TINT, ICON_SIZE + ICON_GAP, theme.muted);
    fault_ = make_icon(root_, LV_SYMBOL_WARNING, 2 * (ICON_SIZE + ICON_GAP), theme.muted);
    rec_ = make_icon(root_, LV_SYMBOL_SAVE, 3 * (ICON_SIZE + ICON_GAP), theme.muted);
    // Only REC takes touches (log marker); a larger hit area for a finger.
    lv_obj_add_flag(rec_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(rec_, 8);
    lv_obj_add_event_cb(rec_, on_rec_clicked, LV_EVENT_CLICKED, this);

    update(VehicleStatus { }, theme);
}

void HeaderStatus::set_marker_callback(MarkerCallback callback, void *context)
{
    marker_callback_ = callback;
    marker_context_ = context;
}

void HeaderStatus::on_rec_clicked(lv_event_t *event)
{
    auto *self = static_cast<HeaderStatus *>(lv_event_get_user_data(event));
    if (!self || !self->last_.recording || !self->marker_callback_)
        return;
    self->marker_callback_(self->marker_context_);
    // Visible acknowledgement: a quick fade-in of the icon.
    lv_obj_fade_in(self->rec_, 400, 0);
}

void HeaderStatus::set_fan_spin(bool spin)
{
    if (spin == fan_spinning_ || !fan_)
        return;
    fan_spinning_ = spin;

    if (spin)
    {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, fan_);
        lv_anim_set_exec_cb(&a, spin_exec);
        lv_anim_set_values(&a, 0, 3600); // 0.1 degree units
        lv_anim_set_duration(&a, FAN_SPIN_MS);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    }
    else
    {
        lv_anim_delete(fan_, spin_exec);
        lv_obj_set_style_transform_rotation(fan_, 0, 0);
    }
}

void HeaderStatus::update(const VehicleStatus &s, const Theme &theme)
{
    if (!root_)
        return;

    if (has_state_ && theme.bg == last_theme_bg_ &&
        s.online == last_.online && s.fan_known == last_.fan_known && s.fan_on == last_.fan_on &&
        s.fuel_pump_known == last_.fuel_pump_known && s.fuel_pump_on == last_.fuel_pump_on &&
        s.faults_known == last_.faults_known && s.faults_present == last_.faults_present &&
        s.alarm_active == last_.alarm_active && s.recording == last_.recording &&
        s.log_on_flash == last_.log_on_flash && s.log_error == last_.log_error)
        return;
    has_state_ = true;
    last_ = s;
    last_theme_bg_ = theme.bg;

    // Off = muted; unknown (no link / bit not mapped) = muted and faded.
    const bool fan_on = s.online && s.fan_known && s.fan_on;
    set_icon(fan_, fan_on, theme.cold, theme.muted, s.online && s.fan_known ? LV_OPA_COVER : LV_OPA_40);
    set_fan_spin(fan_on);

    const bool pump_on = s.online && s.fuel_pump_known && s.fuel_pump_on;
    set_icon(pump_, pump_on, theme.success, theme.muted, s.online && s.fuel_pump_known ? LV_OPA_COVER : LV_OPA_40);

    // Fault codes / alarms stay meaningful only while the link is up.
    const bool faults = s.online && ((s.faults_known && s.faults_present) || s.alarm_active);
    set_icon(fault_, faults, theme.error, theme.muted, s.online && s.faults_known ? LV_OPA_COVER : LV_OPA_40);

    // REC: red while recording, amber while saving to SD, faded when idle
    // (amber faded after a storage error).
    const bool rec_on = s.recording || s.log_on_flash;
    set_icon(rec_, rec_on, s.recording ? theme.error : theme.warning, s.log_error ? theme.warning : theme.muted,
             s.log_error ? LV_OPA_70 : LV_OPA_40);
}
