#include "refuel_panel.hpp"

#include <cmath>
#include <cstdio>

#include "ui_factory.hpp"

namespace {
lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, int y, int w, int h, const char *caption,
                      lv_event_cb_t cb, void *user, uint32_t bg, uint32_t fg)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_bg_color(button, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(t.accent_secondary), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *label = UiFactory::create_label(button, caption, &lv_font_montserrat_12, fg);
    lv_obj_center(label);
    return button;
}

lv_obj_t *make_text(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int x, int y, int w)
{
    lv_obj_t *label = UiFactory::create_label(parent, text, font, color);
    lv_obj_set_pos(label, x, y);
    if (w > 0)
    {
        lv_obj_set_width(label, w);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    }
    return label;
}

// 35.42 -> "35,42" (pt-BR decimal comma).
void comma(char *s)
{
    for (; *s; ++s)
        if (*s == '.') *s = ',';
}
} // namespace

void RefuelPanel::open(lv_obj_t *screen, const Theme &t, const FuelTank::Snapshot &tank,
                       SubmitCallback on_submit, void *context)
{
    if (!screen || root_)
        return;
    screen_ = screen;
    theme_ = t;
    tank_ = tank;
    on_submit_ = on_submit;
    context_ = context;
    liters_ = 0.0f;
    full_ = true;

    root_ = lv_obj_create(screen);
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 320, 240);
    lv_obj_set_style_bg_color(root_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    build_form();
}

void RefuelPanel::close()
{
    pad_.close();
    if (root_)
        lv_obj_delete(root_);
    forget();
}

void RefuelPanel::forget()
{
    pad_.forget();
    screen_ = root_ = liters_label_ = full_button_ = partial_button_ = info_label_ = error_label_ = nullptr;
    on_submit_ = nullptr;
    context_ = nullptr;
}

void RefuelPanel::build_form()
{
    const Theme &t = theme_;
    lv_obj_t *title = UiFactory::create_label(root_, "ABASTECIMENTO", &lv_font_montserrat_14, t.accent);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -10, 7); // top-left: HeaderStatus icons

    make_text(root_, "LITROS", &lv_font_montserrat_12, t.text_secondary, 12, 41, 0);
    lv_obj_t *field = make_button(root_, t, 112, 34, 196, 26, "", on_liters, this, t.surface_alt, t.primary);
    lv_obj_set_style_border_color(field, lv_color_hex(t.border), 0);
    lv_obj_set_style_border_width(field, 1, 0);
    liters_label_ = lv_obj_get_child(field, 0);
    lv_obj_align(liters_label_, LV_ALIGN_LEFT_MID, 2, 0);

    make_text(root_, "TANQUE", &lv_font_montserrat_12, t.text_secondary, 12, 73, 0);
    full_button_ = make_button(root_, t, 112, 66, 94, 26, "CHEIO", on_full, this, t.surface_alt, t.primary);
    partial_button_ = make_button(root_, t, 214, 66, 94, 26, "PARCIAL", on_partial, this, t.surface_alt, t.primary);

    info_label_ = make_text(root_, "", &lv_font_montserrat_12, t.text_secondary, 12, 102, 296);
    error_label_ = make_text(root_, "", &lv_font_montserrat_12, t.error, 12, 176, 296);

    make_button(root_, t, 112, 200, 96, 32, "CANCELAR", on_close, this, t.surface_alt, t.primary);
    make_button(root_, t, 216, 200, 96, 32, "SALVAR", on_save, this, t.accent, t.bg);
    render_form();
}

void RefuelPanel::render_form()
{
    if (!liters_label_)
        return;
    const Theme &t = theme_;
    char text[160];
    if (liters_ > 0.0f)
    {
        std::snprintf(text, sizeof(text), "%.2f L", static_cast<double>(liters_));
        comma(text);
        lv_label_set_text(liters_label_, text);
        lv_obj_set_style_text_color(liters_label_, lv_color_hex(t.primary), 0);
    }
    else
    {
        lv_label_set_text(liters_label_, "toque para digitar");
        lv_obj_set_style_text_color(liters_label_, lv_color_hex(t.muted), 0);
    }

    // Selected option: accent fill.
    lv_obj_set_style_bg_color(full_button_, lv_color_hex(full_ ? t.accent : t.surface_alt), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(full_button_, 0), lv_color_hex(full_ ? t.bg : t.primary), 0);
    lv_obj_set_style_bg_color(partial_button_, lv_color_hex(!full_ ? t.accent : t.surface_alt), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(partial_button_, 0), lv_color_hex(!full_ ? t.bg : t.primary), 0);

    const char *how = full_
        ? (tank_.has_full_baseline
               ? "Encha ate a bomba desarmar. Com o tanque cheio anterior, o consumo real e o fator de consumo sao calculados."
               : "Encha ate a bomba desarmar. Este sera a referencia: o consumo e calibrado no proximo tanque cheio.")
        : "Parcial: o nivel e somado e os litros entram na proxima calibracao.";
    if (std::isfinite(tank_.last_real_kml))
    {
        char kml[16];
        std::snprintf(kml, sizeof(kml), "%.1f", static_cast<double>(tank_.last_real_kml));
        comma(kml);
        std::snprintf(text, sizeof(text), "%s\nUltimo consumo real: %s km/l", how, kml);
    }
    else
        std::snprintf(text, sizeof(text), "%s", how);
    lv_label_set_text(info_label_, text);
}

void RefuelPanel::show_result(const FuelTank::RefuelOutcome &o)
{
    const Theme &t = theme_;
    lv_obj_clean(root_);
    liters_label_ = full_button_ = partial_button_ = info_label_ = error_label_ = nullptr;

    lv_obj_t *title = UiFactory::create_label(root_, "ABASTECIDO", &lv_font_montserrat_14, t.success);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -10, 7);

    char text[120];
    char a[16];
    char b[16];
    if (o.level_known)
    {
        std::snprintf(a, sizeof(a), "%.1f", static_cast<double>(o.level_l));
        comma(a);
        std::snprintf(text, sizeof(text), "Tanque: %s L", a);
        make_text(root_, text, &lv_font_montserrat_18, t.primary, 12, 36, 296);
    }
    else
        make_text(root_, "Nivel desconhecido: registre um tanque cheio para estimar o nivel.",
                  &lv_font_montserrat_12, t.attention, 12, 36, 296);

    if (std::isfinite(o.real_kml))
    {
        std::snprintf(a, sizeof(a), "%.1f", static_cast<double>(o.real_kml));
        comma(a);
        std::snprintf(text, sizeof(text), "Consumo real: %s km/l (%.0f km)", a, static_cast<double>(o.distance_km));
        make_text(root_, text, &lv_font_montserrat_14, t.primary, 12, 72, 296);
    }

    uint32_t color = t.text_secondary;
    switch (o.calibration)
    {
        case FuelTank::Calibration::APPLIED:
            std::snprintf(a, sizeof(a), "%.2f", static_cast<double>(o.new_calibration));
            std::snprintf(text, sizeof(text), "Fator de consumo ajustado: x%s", a);
            color = t.success;
            break;
        case FuelTank::Calibration::BASELINE:
            std::snprintf(text, sizeof(text), "Referencia salva. O consumo sera calibrado no proximo tanque cheio.");
            break;
        case FuelTank::Calibration::TOO_LITTLE:
            std::snprintf(text, sizeof(text), "Pouco combustivel desde o ultimo tanque cheio para calibrar (min. %.0f L). Fator mantido.",
                          static_cast<double>(FuelTank::MIN_CALIBRATION_L));
            color = t.attention;
            break;
        case FuelTank::Calibration::OUT_OF_RANGE:
            std::snprintf(b, sizeof(b), "%.1f", static_cast<double>(o.measured_l));
            comma(b);
            std::snprintf(text, sizeof(text), "Resultado fora da faixa (%s L medidos). Fator mantido: confira os litros.", b);
            color = t.attention;
            break;
        case FuelTank::Calibration::PARTIAL:
        default:
            std::snprintf(text, sizeof(text), "Abastecimento parcial registrado.");
            break;
    }
    make_text(root_, text, &lv_font_montserrat_12, color, 12, 104, 296);
    if (!o.saved)
        make_text(root_, "Falha ao salvar na memoria.", &lv_font_montserrat_12, t.error, 12, 176, 296);

    make_button(root_, t, 216, 200, 96, 32, "OK", on_close, this, t.accent, t.bg);
}

// =========================================================
// Events (LVGL task, lock held)
// =========================================================

bool RefuelPanel::on_liters_entered(double value, void *context)
{
    auto *self = static_cast<RefuelPanel *>(context);
    if (!self || !std::isfinite(value) || value < 0.5 || value > FuelTank::MAX_REFUEL_L)
        return false;
    self->liters_ = static_cast<float>(value);
    self->render_form();
    return true;
}

void RefuelPanel::on_liters(lv_event_t *event)
{
    auto *self = static_cast<RefuelPanel *>(lv_event_get_user_data(event));
    if (!self || !self->root_ || self->pad_.is_open())
        return;
    NumberPad::Spec spec;
    spec.title = "LITROS ABASTECIDOS";
    spec.hint = "0,5 a 200 L";
    spec.unit = "L";
    spec.integer_digits = 3;
    spec.decimals = 2;
    self->pad_.open(self->screen_, self->theme_, spec, self->liters_, on_liters_entered, self);
}

void RefuelPanel::on_full(lv_event_t *event)
{
    auto *self = static_cast<RefuelPanel *>(lv_event_get_user_data(event));
    if (!self || !self->full_button_) return;
    self->full_ = true;
    self->render_form();
}

void RefuelPanel::on_partial(lv_event_t *event)
{
    auto *self = static_cast<RefuelPanel *>(lv_event_get_user_data(event));
    if (!self || !self->partial_button_) return;
    self->full_ = false;
    self->render_form();
}

void RefuelPanel::on_save(lv_event_t *event)
{
    auto *self = static_cast<RefuelPanel *>(lv_event_get_user_data(event));
    if (!self || !self->error_label_)
        return;
    if (self->liters_ <= 0.0f)
    {
        lv_label_set_text(self->error_label_, "Digite os litros abastecidos.");
        return;
    }
    if (!self->on_submit_)
    {
        lv_label_set_text(self->error_label_, "Indisponivel.");
        return;
    }
    const FuelTank::RefuelOutcome outcome = self->on_submit_(self->liters_, self->full_, self->context_);
    self->show_result(outcome);
}

void RefuelPanel::on_close(lv_event_t *event)
{
    auto *self = static_cast<RefuelPanel *>(lv_event_get_user_data(event));
    if (self)
        self->close();
}
