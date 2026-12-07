#include "graphs_screen.hpp"
#include "screen_ui.hpp"
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "GRAPHS_SCREEN";

namespace {
struct SignalInfo {
    const char *name;
    const char *format; // value text, already in display units
    float min, max;     // Y range in display units
    float scale;        // chart stores integers: display value x scale
};

// Ranges are the useful operating window, not the sensor limits, so the
// line uses the full chart height.
constexpr SignalInfo SIGNAL_INFO[] = {
    {"RPM",  "%.0f",      0.0f, 7000.0f,  1.0f},
    {"TEMP", "%.0f C",  -20.0f,  130.0f,  1.0f},
    {"MAP",  "%.0f kPa",  0.0f,  110.0f,  1.0f},
    {"TPS",  "%.0f %%",   0.0f,  100.0f,  1.0f},
    {"O2",   "%.0f mV",   0.0f, 1000.0f,  1.0f},
    {"BAT",  "%.1f V",    8.0f,   16.0f, 10.0f}, // 0.1 V resolution
};
static_assert(sizeof(SIGNAL_INFO) / sizeof(SIGNAL_INFO[0]) == static_cast<std::size_t>(GraphsScreen::Signal::COUNT));

float reading(const GraphSample &s, std::size_t sig) {
    switch (sig) {
        case 0: return s.rpm;
        case 1: return s.coolant_c;
        case 2: return s.map_kpa;
        case 3: return s.tps_percent;
        case 4: return s.oxygen_v * 1000.0f; // plot O2 as millivolts
        case 5: return s.battery_v;
        default: return NAN;
    }
}

constexpr std::size_t RPM_SIGNAL = static_cast<std::size_t>(GraphsScreen::Signal::RPM);

// Desired idle RPM, drawn only under the RPM signal (0 = unknown: gap).
float target_reading(const GraphSample &s, std::size_t sig) {
    return sig == RPM_SIGNAL && s.desired_rpm > 0.0f ? s.desired_rpm : NAN;
}

// Skips the relayout when the text did not change (called on every sample).
void set_label(lv_obj_t *label, const char *text) {
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0) lv_label_set_text(label, text);
}

int32_t to_point(float v, const SignalInfo &info) {
    if (!std::isfinite(v)) return LV_CHART_POINT_NONE;
    // Clamp so out-of-range values pin to the edge instead of vanishing.
    const float c = v < info.min ? info.min : (v > info.max ? info.max : v);
    return static_cast<int32_t>(std::lround(c * info.scale));
}
} // namespace

void GraphsScreen::create() {
    if (screen_) return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "GRAPHS / LIVE");
    CorsairUI::card(screen_, t, 8, 32, 304, 151);

    reading_ = CorsairUI::label(screen_, "RPM: --", &lv_font_montserrat_14, t.primary, 16, 38, 140);
    stats_ = CorsairUI::label(screen_, "", &lv_font_montserrat_12, t.text_secondary, 156, 40, 148);
    lv_obj_set_style_text_align(stats_, LV_TEXT_ALIGN_RIGHT, 0);
    range_ = CorsairUI::label(screen_, "", &lv_font_montserrat_10, t.muted, 16, 168, 288);
    lv_obj_set_style_text_align(range_, LV_TEXT_ALIGN_RIGHT, 0);

    chart_ = lv_chart_create(screen_);
    lv_obj_set_pos(chart_, 16, 58);
    lv_obj_set_size(chart_, 288, 110);
    lv_chart_set_type(chart_, LV_CHART_TYPE_LINE);
    lv_chart_set_update_mode(chart_, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_point_count(chart_, CAPACITY);
    lv_chart_set_div_line_count(chart_, 3, 0);
    lv_obj_set_style_bg_color(chart_, lv_color_hex(t.surface), 0);
    lv_obj_set_style_bg_opa(chart_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chart_, 0, 0);
    lv_obj_set_style_pad_all(chart_, 2, 0);
    lv_obj_set_style_line_color(chart_, lv_color_hex(t.surface_alt), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart_, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart_, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(chart_, 0, 0, LV_PART_INDICATOR); // no point dots: cheaper and cleaner
    CorsairUI::gesture(chart_);
    // Target first so the live line is drawn over it.
    target_series_ = lv_chart_add_series(chart_, lv_color_hex(t.info), LV_CHART_AXIS_PRIMARY_Y);
    series_ = lv_chart_add_series(chart_, lv_color_hex(t.accent), LV_CHART_AXIS_PRIMARY_Y);

    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        const int x = 8 + static_cast<int>(i % 3) * 103;
        const int y = 188 + static_cast<int>(i / 3) * 25;
        lv_obj_t *b = lv_button_create(screen_);
        buttons_[i] = b;
        lv_obj_set_pos(b, x, y);
        lv_obj_set_size(b, 98, 22);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_user_data(b, reinterpret_cast<void *>(static_cast<uintptr_t>(i + 1)));
        lv_obj_add_event_cb(b, selected_cb, LV_EVENT_CLICKED, this);
        CorsairUI::gesture(b);
        captions_[i] = CorsairUI::label(b, SIGNAL_INFO[i].name, &lv_font_montserrat_12, t.primary, 0, 0);
        lv_obj_center(captions_[i]);
    }
    style_buttons();
    dirty_ = true;
    render_all();
    DBG_LOGI(TAG, "Graphs screen created");
}

void GraphsScreen::selected_cb(lv_event_t *event) {
    auto *self = static_cast<GraphsScreen *>(lv_event_get_user_data(event));
    if (!self) return;
    auto *target = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    const uintptr_t index = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(target));
    if (index >= 1 && index <= static_cast<uintptr_t>(Signal::COUNT)) self->select(static_cast<Signal>(index - 1));
}

void GraphsScreen::select(Signal signal) {
    if (signal >= Signal::COUNT || signal == signal_) return;
    signal_ = signal;
    style_buttons();
    render_all();
}

void GraphsScreen::style_buttons() {
    const Theme &t = theme_.get_theme();
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        if (!buttons_[i]) continue;
        const bool on = i == static_cast<std::size_t>(signal_);
        lv_obj_set_style_bg_color(buttons_[i], lv_color_hex(on ? t.accent : t.surface), 0);
        lv_obj_set_style_border_color(buttons_[i], lv_color_hex(on ? t.accent : t.surface_alt), 0);
        lv_obj_set_style_text_color(captions_[i], lv_color_hex(on ? t.bg : t.text_secondary), 0);
    }
}

void GraphsScreen::push_sample(const GraphSample &sample, bool visible) {
    samples_[cursor_] = sample;
    cursor_ = (cursor_ + 1) % CAPACITY;
    if (count_ < CAPACITY) ++count_;

    if (!screen_ || !visible) {
        dirty_ = true; // catch up with one full redraw when shown
        return;
    }
    if (dirty_) render_all();
    else {
        append_point(sample);
        render_text();
    }
}

void GraphsScreen::append_point(const GraphSample &sample) {
    const auto sig = static_cast<std::size_t>(signal_);
    lv_chart_set_next_value(chart_, series_, to_point(reading(sample, sig), SIGNAL_INFO[sig]));
    lv_chart_set_next_value(chart_, target_series_, to_point(target_reading(sample, sig), SIGNAL_INFO[sig]));
    lv_chart_refresh(chart_);
}

void GraphsScreen::render_all() {
    if (!chart_ || !series_ || !target_series_) return;
    const auto sig = static_cast<std::size_t>(signal_);
    const SignalInfo &info = SIGNAL_INFO[sig];
    lv_chart_set_range(chart_, LV_CHART_AXIS_PRIMARY_Y,
                       static_cast<int32_t>(std::lround(info.min * info.scale)),
                       static_cast<int32_t>(std::lround(info.max * info.scale)));

    // Feed CAPACITY points oldest-first through set_next_value so the series'
    // circular start index stays consistent with later incremental appends.
    const std::size_t first = (cursor_ + CAPACITY - count_) % CAPACITY;
    for (std::size_t i = 0; i < CAPACITY; ++i) {
        int32_t point = LV_CHART_POINT_NONE;
        int32_t target = LV_CHART_POINT_NONE;
        if (i >= CAPACITY - count_) {
            const std::size_t idx = (first + i - (CAPACITY - count_)) % CAPACITY;
            point = to_point(reading(samples_[idx], sig), info);
            target = to_point(target_reading(samples_[idx], sig), info);
        }
        lv_chart_set_next_value(chart_, series_, point);
        lv_chart_set_next_value(chart_, target_series_, target);
    }
    lv_chart_refresh(chart_);
    dirty_ = false;
    render_text();
}

void GraphsScreen::render_text() {
    const auto sig = static_cast<std::size_t>(signal_);
    const SignalInfo &info = SIGNAL_INFO[sig];
    char value[24];
    char s[48];

    const float last = count_ ? reading(samples_[(cursor_ + CAPACITY - 1) % CAPACITY], sig) : NAN;
    if (std::isfinite(last)) {
        std::snprintf(value, sizeof(value), info.format, static_cast<double>(last));
        std::snprintf(s, sizeof(s), "%s: %s", info.name, value);
    } else {
        std::snprintf(s, sizeof(s), "%s: --", info.name);
    }
    lv_label_set_text(reading_, s);
    lv_obj_set_style_text_color(reading_, lv_color_hex(std::isfinite(last) ? theme_.get_theme().primary : theme_.get_theme().muted), 0);

    // Min/max over the visible window.
    float lo = INFINITY, hi = -INFINITY;
    for (std::size_t i = 0; i < count_; ++i) {
        const float v = reading(samples_[i], sig);
        if (!std::isfinite(v)) continue;
        lo = v < lo ? v : lo;
        hi = v > hi ? v : hi;
    }
    if (std::isfinite(lo)) {
        char a[16], z[16];
        std::snprintf(a, sizeof(a), info.format, static_cast<double>(lo));
        std::snprintf(z, sizeof(z), info.format, static_cast<double>(hi));
        std::snprintf(s, sizeof(s), "min %s  max %s", a, z);
    } else {
        s[0] = '\0';
    }
    lv_label_set_text(stats_, s);

    // Range line; on the RPM chart it also names the blue target line.
    const float target = count_ ? target_reading(samples_[(cursor_ + CAPACITY - 1) % CAPACITY], sig) : NAN;
    char legend[24] = "";
    if (std::isfinite(target))
        std::snprintf(legend, sizeof(legend), "alvo %.0f  |  ", static_cast<double>(target));
    char range[80];
    std::snprintf(range, sizeof(range), "%s%g .. %g  |  %lu s", legend, static_cast<double>(info.min),
                  static_cast<double>(info.max), static_cast<unsigned long>(CAPACITY * SAMPLE_MS / 1000));
    set_label(range_, range);
}

void GraphsScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = chart_ = reading_ = stats_ = range_ = nullptr;
    series_ = target_series_ = nullptr;
    buttons_ = { };
    captions_ = { };
    dirty_ = true; // history is kept; redraw it all when shown again
}
