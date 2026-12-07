#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "lvgl.h"
#include "theme_manager.hpp"

struct GraphSample {
    float rpm = std::numeric_limits<float>::quiet_NaN();
    float desired_rpm = std::numeric_limits<float>::quiet_NaN(); // target line on the RPM chart
    float coolant_c = std::numeric_limits<float>::quiet_NaN();
    float map_kpa = std::numeric_limits<float>::quiet_NaN();
    float tps_percent = std::numeric_limits<float>::quiet_NaN();
    float oxygen_v = std::numeric_limits<float>::quiet_NaN();
    float battery_v = std::numeric_limits<float>::quiet_NaN();
};

// Keeps a rolling history even while hidden, so the chart is already full
// when the user opens the screen. Only touches LVGL when visible.
class GraphsScreen {
public:
    enum class Signal : uint8_t { RPM, COOLANT, MAP, TPS, OXYGEN, BATTERY, COUNT };
    static constexpr std::size_t CAPACITY = 60;   // points on the chart
    static constexpr uint32_t SAMPLE_MS = 500;    // 60 x 0.5 s = 30 s window

    explicit GraphsScreen(ThemeManager &theme) : theme_(theme) {}
    void create();
    // Frees every LVGL object of this page (data and settings are kept);
    // create() builds it again. ScreenManager calls it when leaving the page.
    void destroy();
    // Under LVGL lock. A NaN field leaves a gap (no data at that moment).
    void push_sample(const GraphSample &sample, bool visible);
    void select(Signal signal);
    lv_obj_t *get_screen() const { return screen_; }

private:
    static constexpr std::size_t SIGNALS = static_cast<std::size_t>(Signal::COUNT);
    ThemeManager &theme_;
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *chart_ = nullptr;
    lv_chart_series_t *series_ = nullptr;
    lv_chart_series_t *target_series_ = nullptr; // desired idle RPM, RPM chart only
    lv_obj_t *reading_ = nullptr;
    lv_obj_t *stats_ = nullptr;
    lv_obj_t *range_ = nullptr;
    std::array<lv_obj_t *, SIGNALS> buttons_ { };
    std::array<lv_obj_t *, SIGNALS> captions_ { };
    Signal signal_ = Signal::RPM;
    std::array<GraphSample, CAPACITY> samples_ { };
    std::size_t count_ = 0;
    std::size_t cursor_ = 0;
    bool dirty_ = true; // chart out of sync with samples_ (hidden pushes / new signal)

    static void selected_cb(lv_event_t *event);
    void render_all();
    void append_point(const GraphSample &sample);
    void render_text();
    void style_buttons();
};
