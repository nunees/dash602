#include "performance_screen.hpp"
#include "screen_ui.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "debug_log.hpp"

static constexpr const char *TAG = "PERFORMANCE_SCREEN";

namespace {
constexpr uint32_t RESET_CONFIRM_MS = 3000;
constexpr const char *TILE_TITLES[PerformanceTimer::COUNT] = { "0-100 km/h", "400 m", "60-100 km/h", "100-0 km/h" };

void set_text(lv_obj_t *label, const char *text)
{
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(label, text);
}

bool same_result(const PerformanceTimer::Result &a, const PerformanceTimer::Result &b)
{
    const auto eq = [](float x, float y) { return (std::isnan(x) && std::isnan(y)) || x == y; };
    return eq(a.seconds, b.seconds) && eq(a.extra, b.extra);
}
} // namespace

void PerformanceScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "PERFORMANCE");

    status_pill_ = CorsairUI::label(screen_, "SEM SINAL", &lv_font_montserrat_10, t.bg, 0, 0);
    lv_obj_set_style_bg_opa(status_pill_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status_pill_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(status_pill_, 8, 0);
    lv_obj_set_style_pad_ver(status_pill_, 2, 0);
    lv_obj_set_style_text_letter_space(status_pill_, 1, 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);

    // Live / last result.
    time_label_ = CorsairUI::label(screen_, "--.-- s", &lv_font_montserrat_42, t.muted, 12, 38, 180);
    test_label_ = CorsairUI::label(screen_, "aguardando", &lv_font_montserrat_18, t.text_secondary, 196, 42, 118);
    speed_label_ = CorsairUI::label(screen_, "-- km/h", &lv_font_montserrat_14, t.muted, 196, 68, 118);

    for (std::size_t i = 0; i < tiles_.size(); ++i)
    {
        const lv_coord_t x = (i % 2) ? 163 : 6;
        const lv_coord_t y = (i / 2) ? 152 : 98;
        tiles_[i].create(screen_, t, x, y, 151, 50, TILE_TITLES[i], &lv_font_montserrat_16, false);
        tiles_[i].set_unavailable("--", t.muted);
    }

    CorsairUI::label(screen_, "Pare o carro: 0-100 / 400 m armam sozinhos", &lv_font_montserrat_10, t.muted, 8, 213, 180);

    reset_button_ = lv_button_create(screen_);
    lv_obj_set_pos(reset_button_, 192, 206);
    lv_obj_set_size(reset_button_, 122, 28);
    lv_obj_set_style_radius(reset_button_, 6, 0);
    lv_obj_set_style_shadow_width(reset_button_, 0, 0);
    lv_obj_set_style_border_width(reset_button_, 0, 0);
    lv_obj_add_event_cb(reset_button_, on_reset, LV_EVENT_CLICKED, this);
    CorsairUI::gesture(reset_button_);
    reset_label_ = CorsairUI::label(reset_button_, "ZERAR", &lv_font_montserrat_12, t.primary, 0, 0);
    lv_obj_center(reset_label_);
    style_reset();

    set_status(Status::OFFLINE);
    DBG_LOGI(TAG, "Performance screen created");
}

void PerformanceScreen::set_reset_callback(ResetCallback callback, void *context)
{
    reset_callback_ = callback;
    reset_context_ = context;
}

void PerformanceScreen::set_status(Status status)
{
    if (status == status_ || !status_pill_)
        return;
    status_ = status;
    const Theme &t = theme_.get_theme();
    const char *text = "SEM SINAL";
    uint32_t bg = t.error, fg = t.bg;
    switch (status)
    {
        case Status::OFFLINE: text = "SEM SINAL";    bg = t.error; break;
        case Status::WAITING: text = "EM MOVIMENTO"; bg = t.surface_alt; fg = t.text_secondary; break;
        case Status::READY:   text = "PRONTO";       bg = t.success; break;
        case Status::TIMING:  text = "MEDINDO";      bg = t.accent; break;
        default: break;
    }
    lv_label_set_text(status_pill_, text);
    lv_obj_set_style_bg_color(status_pill_, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(status_pill_, lv_color_hex(fg), 0);
    lv_obj_align(status_pill_, LV_ALIGN_TOP_MID, 0, 4);
}

void PerformanceScreen::render_tiles(const PerformanceTimer::Snapshot &s)
{
    const Theme &t = theme_.get_theme();
    char text[32];
    for (std::size_t i = 0; i < tiles_.size(); ++i)
    {
        const auto &last = s.last[i];
        const auto &best = s.best[i];
        if (std::isfinite(best.seconds))
            std::snprintf(text, sizeof(text), "%s  rec %.2f", TILE_TITLES[i], static_cast<double>(best.seconds));
        else
            std::snprintf(text, sizeof(text), "%s", TILE_TITLES[i]);
        tiles_[i].set_caption(text);

        if (!std::isfinite(last.seconds))
        {
            tiles_[i].set_unavailable("--", t.muted);
            continue;
        }
        const auto test = static_cast<PerformanceTimer::Test>(i);
        if (test == PerformanceTimer::Test::QUARTER && std::isfinite(last.extra))
            std::snprintf(text, sizeof(text), "%.2f s  %.0f km/h", static_cast<double>(last.seconds), static_cast<double>(last.extra));
        else if (test == PerformanceTimer::Test::BRAKE_100_0 && std::isfinite(last.extra))
            std::snprintf(text, sizeof(text), "%.2f s  %.0f m", static_cast<double>(last.seconds), static_cast<double>(last.extra));
        else
            std::snprintf(text, sizeof(text), "%.2f s", static_cast<double>(last.seconds));
        const bool record = same_result(last, best);
        tiles_[i].set_value(text, record ? t.success : t.primary);
    }
}

void PerformanceScreen::update(const PerformanceTimer::Snapshot &s, bool online)
{
    if (!screen_)
        return;
    const Theme &t = theme_.get_theme();
    if (reset_armed_at_ && lv_tick_elaps(reset_armed_at_) > RESET_CONFIRM_MS)
    {
        reset_armed_at_ = 0;
        style_reset();
    }

    char text[32];
    if (!online)
    {
        set_status(Status::OFFLINE);
        set_text(speed_label_, "-- km/h");
    }
    else
    {
        set_status(s.running >= 0 ? Status::TIMING : s.launch_armed ? Status::READY : Status::WAITING);
        std::snprintf(text, sizeof(text), "%.0f km/h", static_cast<double>(s.speed_kmh));
        set_text(speed_label_, text);
        lv_obj_set_style_text_color(speed_label_, lv_color_hex(t.primary), 0);
    }

    if (online && s.running >= 0)
    {
        // Live clock (refreshed every 250 ms; one decimal is honest).
        std::snprintf(text, sizeof(text), "%.1f s", static_cast<double>(s.running_seconds));
        set_text(time_label_, text);
        lv_obj_set_style_text_color(time_label_, lv_color_hex(t.accent), 0);
        set_text(test_label_, PerformanceTimer::name(static_cast<PerformanceTimer::Test>(s.running)));
    }
    else if (s.result_count != shown_results_ && shown_results_ != UINT32_MAX)
    {
        // A run just finished: show the result that changed.
        for (std::size_t i = 0; i < PerformanceTimer::COUNT; ++i)
        {
            if (same_result(s.last[i], last_.last[i])) continue;
            std::snprintf(text, sizeof(text), "%.2f s", static_cast<double>(s.last[i].seconds));
            set_text(time_label_, text);
            const bool record = same_result(s.last[i], s.best[i]);
            lv_obj_set_style_text_color(time_label_, lv_color_hex(record ? t.success : t.primary), 0);
            std::snprintf(text, sizeof(text), "%s%s", PerformanceTimer::name(static_cast<PerformanceTimer::Test>(i)),
                          record ? "  REC!" : "");
            set_text(test_label_, text);
        }
    }
    else if (last_running_ >= 0 && s.running < 0 && s.result_count == shown_results_)
    {
        set_text(time_label_, "--.-- s");
        lv_obj_set_style_text_color(time_label_, lv_color_hex(t.muted), 0);
        set_text(test_label_, "abortado");
    }

    if (s.result_count != shown_results_ || std::memcmp(&s.best, &last_.best, sizeof(s.best)) != 0 ||
        shown_results_ == UINT32_MAX)
        render_tiles(s);
    shown_results_ = s.result_count;
    last_running_ = online ? s.running : -1;
    last_ = s;
}

void PerformanceScreen::style_reset()
{
    const Theme &t = theme_.get_theme();
    const bool armed = reset_armed_at_ != 0;
    lv_obj_set_style_bg_color(reset_button_, lv_color_hex(armed ? t.error : t.surface_alt), 0);
    lv_obj_set_style_text_color(reset_label_, lv_color_hex(armed ? t.bg : t.primary), 0);
    set_text(reset_label_, armed ? "CONFIRMA?" : "ZERAR RECORDES");
}

void PerformanceScreen::on_reset(lv_event_t *event)
{
    auto *self = static_cast<PerformanceScreen *>(lv_event_get_user_data(event));
    if (!self) return;
    if (self->reset_armed_at_ == 0)
    {
        self->reset_armed_at_ = lv_tick_get();
        if (self->reset_armed_at_ == 0) self->reset_armed_at_ = 1;
    }
    else
    {
        self->reset_armed_at_ = 0;
        if (self->reset_callback_) self->reset_callback_(self->reset_context_);
    }
    self->style_reset();
}

void PerformanceScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = status_pill_ = time_label_ = test_label_ = speed_label_ = reset_button_ = reset_label_ = nullptr;
    tiles_ = { };
    status_ = Status::NONE;
    shown_results_ = UINT32_MAX;
    last_running_ = -1;
    reset_armed_at_ = 0;
}
