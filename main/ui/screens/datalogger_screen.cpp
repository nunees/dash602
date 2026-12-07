#include "datalogger_screen.hpp"
#include "screen_ui.hpp"

#include <cstdio>
#include <cstring>

#include "debug_log.hpp"

static constexpr const char *TAG = "DATALOGGER_SCREEN";

namespace {
void set_text(lv_obj_t *label, const char *text)
{
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(label, text);
}

lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, int y, int w, int h,
                      const lv_font_t *font, lv_event_cb_t cb, void *user, lv_obj_t **label_out)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    CorsairUI::gesture(b);
    *label_out = CorsairUI::label(b, "", font, t.primary, 0, 0);
    lv_obj_center(*label_out);
    return b;
}

bool same(const DataLogger::Status &a, const DataLogger::Status &b)
{
    return a.state == b.state && a.recording == b.recording && a.session == b.session &&
           a.elapsed_s == b.elapsed_s && a.samples == b.samples && a.dropped == b.dropped &&
           a.flash_ok == b.flash_ok && a.flash_used_percent == b.flash_used_percent &&
           a.pending == b.pending && a.export_percent == b.export_percent &&
           a.last_result == b.last_result && a.last_exported == b.last_exported &&
           a.raw_enabled == b.raw_enabled && a.raw_recording == b.raw_recording;
}
} // namespace

void DataloggerScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "DATALOGGER");

    pill_ = CorsairUI::label(screen_, "", &lv_font_montserrat_10, t.bg, 0, 0);
    lv_obj_set_style_bg_opa(pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(pill_, 8, 0);
    lv_obj_set_style_pad_ver(pill_, 2, 0);
    lv_obj_set_style_text_letter_space(pill_, 1, 0);

    main_button_ = make_button(screen_, t, 8, 34, 224, 54, &lv_font_montserrat_16, on_main, this, &main_label_);
    raw_button_ = make_button(screen_, t, 238, 34, 74, 54, &lv_font_montserrat_12, on_raw, this, &raw_label_);
    lv_obj_set_style_text_align(raw_label_, LV_TEXT_ALIGN_CENTER, 0);

    time_.create(screen_, t, 6, 94, 151, 50, "TEMPO", &lv_font_montserrat_18, false);
    samples_.create(screen_, t, 163, 94, 151, 50, "AMOSTRAS", &lv_font_montserrat_18, false);
    memory_.create(screen_, t, 6, 148, 151, 50, "MEMORIA INTERNA", &lv_font_montserrat_18, true);
    pending_.create(screen_, t, 163, 148, 151, 50, "AGUARDANDO SD", &lv_font_montserrat_18, false);

    message_ = CorsairUI::label(screen_, "", &lv_font_montserrat_10, t.text_secondary, 8, 204, 190);
    lv_label_set_long_mode(message_, LV_LABEL_LONG_WRAP);
    side_button_ = make_button(screen_, t, 204, 204, 110, 30, &lv_font_montserrat_12, on_side, this, &side_label_);

    render(DataLogger::Status { }, false);
    DBG_LOGI(TAG, "Datalogger screen created");
}

void DataloggerScreen::set_action_callback(ActionCallback callback, void *context)
{
    callback_ = callback;
    context_ = context;
}

void DataloggerScreen::set_pill(Pill pill)
{
    if (pill == pill_state_)
        return;
    pill_state_ = pill;
    const Theme &t = theme_.get_theme();
    const char *text = "PARADO";
    uint32_t bg = t.surface_alt, fg = t.text_secondary;
    switch (pill)
    {
        case Pill::STARTING:  text = "INICIANDO";  break;
        case Pill::IDLE:      text = "PARADO";     break;
        case Pill::RECORDING: text = "GRAVANDO";   bg = t.error;   fg = t.bg; break;
        case Pill::EXPORTING: text = "SALVANDO NO SD"; bg = t.warning; fg = t.bg; break;
        case Pill::NO_SIGNAL: text = "SEM SINAL";  bg = t.error;   fg = t.bg; break;
        default: break;
    }
    lv_label_set_text(pill_, text);
    lv_obj_set_style_bg_color(pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(pill_, lv_color_hex(fg), 0);
    lv_obj_align(pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void DataloggerScreen::update(const DataLogger::Status &s, bool online)
{
    if (!screen_)
        return;
    if (has_last_ && online == last_online_ && same(s, last_))
        return;
    last_online_ = online;
    render(s, online);
}

void DataloggerScreen::render(const DataLogger::Status &s, bool online)
{
    const Theme &t = theme_.get_theme();
    last_ = s;
    has_last_ = true;
    char text[64];

    const bool exporting = s.state == DataLogger::State::EXPORTING;
    const bool starting = s.state == DataLogger::State::STARTING;
    set_pill(starting ? Pill::STARTING : exporting ? Pill::EXPORTING : s.recording ? Pill::RECORDING
             : online ? Pill::IDLE : Pill::NO_SIGNAL);

    // ---- Main button: INICIAR / PARAR / progress ------------------------------
    uint32_t bg = t.success;
    if (exporting)
    {
        std::snprintf(text, sizeof(text), "SALVANDO NO SD  %u%%", static_cast<unsigned>(s.export_percent));
        bg = t.surface_alt;
    }
    else if (starting)
    {
        std::snprintf(text, sizeof(text), "PREPARANDO MEMORIA...");
        bg = t.surface_alt;
    }
    else if (s.recording)
    {
        std::snprintf(text, sizeof(text), LV_SYMBOL_STOP "  PARAR  (sessao %lu)", static_cast<unsigned long>(s.session));
        bg = t.error;
    }
    else
    {
        std::snprintf(text, sizeof(text), LV_SYMBOL_PLAY "  INICIAR");
    }
    set_text(main_label_, text);
    lv_obj_set_style_bg_color(main_button_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(main_label_, lv_color_hex(exporting || starting ? t.text_secondary : t.bg), 0);
    if (exporting || starting) lv_obj_add_state(main_button_, LV_STATE_DISABLED);
    else lv_obj_remove_state(main_button_, LV_STATE_DISABLED);

    // ---- RAW toggle: locked while recording / exporting -------------------------
    const bool raw_on = s.recording ? s.raw_recording : s.raw_enabled;
    const bool raw_locked = s.recording || exporting || starting;
    set_text(raw_label_, raw_on ? "RAW\nLIGADO" : "RAW\nDESLIG.");
    lv_obj_set_style_bg_color(raw_button_, lv_color_hex(raw_on ? t.info : t.surface_alt), 0);
    lv_obj_set_style_text_color(raw_label_, lv_color_hex(raw_on ? t.bg : t.text_secondary), 0);
    lv_obj_set_style_bg_opa(raw_button_, raw_locked ? LV_OPA_50 : LV_OPA_COVER, 0);
    if (raw_locked) lv_obj_add_state(raw_button_, LV_STATE_DISABLED);
    else lv_obj_remove_state(raw_button_, LV_STATE_DISABLED);

    // ---- Tiles ---------------------------------------------------------------------
    if (s.recording)
    {
        std::snprintf(text, sizeof(text), "%02lu:%02lu", static_cast<unsigned long>(s.elapsed_s / 60),
                      static_cast<unsigned long>(s.elapsed_s % 60));
        time_.set_value(text, t.primary);
        std::snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(s.samples));
        samples_.set_value(text, s.dropped ? t.warning : t.primary);
        if (s.dropped)
        {
            std::snprintf(text, sizeof(text), "AMOSTRAS  %lu perdidas", static_cast<unsigned long>(s.dropped));
            samples_.set_caption(text);
        }
        else
        {
            samples_.set_caption("AMOSTRAS");
        }
    }
    else
    {
        time_.set_unavailable("--:--", t.muted);
        samples_.set_unavailable("--", t.muted);
        samples_.set_caption("AMOSTRAS");
    }

    if (s.flash_ok)
    {
        const uint8_t used = s.flash_used_percent;
        const uint32_t c = used >= 85 ? t.error : used >= 60 ? t.warning : t.success;
        std::snprintf(text, sizeof(text), "%u%%", static_cast<unsigned>(used));
        memory_.set_value(text, used >= 85 ? t.error : t.primary);
        memory_.set_level(used / 100.0f, c);
    }
    else
    {
        memory_.set_unavailable(starting ? "..." : "ERRO", starting ? t.muted : t.error);
        memory_.set_level(-1.0f, t.muted);
    }
    std::snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(s.pending));
    pending_.set_value(text, s.pending ? t.warning : t.primary);

    // ---- Message + secondary button ---------------------------------------------
    const char *msg = "";
    char buf[96];
    if (exporting)
        msg = "Toque pausado enquanto grava no cartao SD.";
    else if (s.recording)
        msg = s.raw_recording ? "Gravando com pacotes brutos (RAW). Use MARCAR ao mudar algo no carro."
                              : "Gravando na memoria interna. Ao parar, salva em CSV no SD.";
    else
    {
        switch (s.last_result)
        {
            case DataLogger::Result::EXPORTED:
                std::snprintf(buf, sizeof(buf), "LOG%05lu.CSV salvo no SD (pasta LOGS).",
                              static_cast<unsigned long>(s.last_exported));
                msg = buf;
                break;
            case DataLogger::Result::NO_SD:
                msg = "Sem cartao SD: gravacao guardada na memoria interna.";
                break;
            case DataLogger::Result::FLASH_FULL:
                msg = "Memoria interna cheia: exporte para o SD.";
                break;
            case DataLogger::Result::FLASH_ERROR:
                msg = "Erro na memoria interna.";
                break;
            case DataLogger::Result::WRITE_ERROR:
                msg = "Erro ao gravar no SD; dados mantidos na memoria.";
                break;
            default:
                msg = online ? "Pronto para gravar." : "Aguardando dados da ECU.";
                break;
        }
    }
    set_text(message_, msg);
    lv_obj_set_style_text_color(message_, lv_color_hex(
        s.last_result == DataLogger::Result::EXPORTED || s.recording || exporting ? t.text_secondary
        : s.last_result == DataLogger::Result::NONE ? t.muted : t.warning), 0);

    // MARCAR while recording; EXPORTAR when something waits for the card.
    const bool mark = s.recording;
    const bool can_export = !s.recording && !exporting && !starting && s.pending > 0;
    if (mark || can_export)
    {
        lv_obj_remove_flag(side_button_, LV_OBJ_FLAG_HIDDEN);
        set_text(side_label_, mark ? LV_SYMBOL_BELL " MARCAR" : LV_SYMBOL_SD_CARD " EXPORTAR");
        lv_obj_set_style_bg_color(side_button_, lv_color_hex(mark ? t.accent : t.warning), 0);
        lv_obj_set_style_text_color(side_label_, lv_color_hex(t.bg), 0);
    }
    else
    {
        lv_obj_add_flag(side_button_, LV_OBJ_FLAG_HIDDEN);
    }
}

void DataloggerScreen::on_main(lv_event_t *event)
{
    auto *self = static_cast<DataloggerScreen *>(lv_event_get_user_data(event));
    if (!self || !self->callback_) return;
    const auto state = self->last_.state;
    if (state == DataLogger::State::EXPORTING || state == DataLogger::State::STARTING) return;
    self->callback_(self->last_.recording ? Action::STOP : Action::START, self->context_);
}

void DataloggerScreen::on_raw(lv_event_t *event)
{
    auto *self = static_cast<DataloggerScreen *>(lv_event_get_user_data(event));
    if (!self || !self->callback_ || self->last_.recording ||
        self->last_.state != DataLogger::State::IDLE)
        return;
    self->callback_(self->last_.raw_enabled ? Action::RAW_OFF : Action::RAW_ON, self->context_);
}

void DataloggerScreen::on_side(lv_event_t *event)
{
    auto *self = static_cast<DataloggerScreen *>(lv_event_get_user_data(event));
    if (!self || !self->callback_) return;
    if (self->last_.recording)
    {
        self->callback_(Action::MARK, self->context_);
        lv_obj_fade_in(self->side_button_, 300, 0); // tap feedback
    }
    else if (self->last_.pending > 0)
    {
        self->callback_(Action::EXPORT, self->context_);
    }
}

void DataloggerScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = pill_ = main_button_ = main_label_ = side_button_ = side_label_ = message_ = nullptr;
    raw_button_ = raw_label_ = nullptr;
    time_ = samples_ = memory_ = pending_ = GaugeTile { };
    pill_state_ = Pill::NONE;
    has_last_ = false;
}
