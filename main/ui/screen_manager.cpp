#include "screen_manager.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <array>
#include <cstdlib>
#include <limits>

#include "esp_log.h"

#include "dtc_raw_flags.hpp"
#include "fuel_profile.hpp"
#include "debug_log.hpp"

static constexpr const char *TAG = "SCREEN_MANAGER";

namespace {
// On informational screens the containers do not need to scroll.
// LVGL does not report gestures when a widget is being scrolled.
// Leave Settings children scrollable for its dropdowns and sliders.
void prepare_navigation_tree(lv_obj_t *obj, bool disable_scroll)
{
    if (!obj)
        return;

    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);

    if (disable_scroll)
    {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(obj, LV_OBJ_FLAG_PRESS_LOCK);
    }

    const uint32_t count = lv_obj_get_child_count(obj);

    for (uint32_t i = 0; i < count; ++i)
    {
        prepare_navigation_tree(lv_obj_get_child(obj, static_cast<int32_t>(i)), disable_scroll);
    }
}

// Swipe navigation lives at the input-device level.  It does not depend on
// LV_EVENT_GESTURE or gesture bubbling through child cards and labels.
// A swipe must contain actual movement samples while the finger stays down.
// If the XPT2046 reports only isolated presses, the logs will reveal that.
struct TouchTracking
{
    lv_indev_t *device = nullptr;
    bool tracking = false;
    lv_point_t origin { };
    lv_point_t last { };
    uint32_t began_at = 0;
    uint32_t last_trace_at = 0;
};

TouchTracking touch_tracking { }; // One touchscreen on this CYD.

// Negative dx = finger moved left -> next screen.
// Pure calculation kept separate from the LVGL callback.
int swipe_direction(int32_t dx, int32_t dy, uint32_t duration_ms)
{
    constexpr int32_t MIN_HORIZONTAL_PX = 65;
    constexpr uint32_t MAX_DURATION_MS = 1800;
    if (duration_ms > MAX_DURATION_MS || std::abs(dx) < MIN_HORIZONTAL_PX)
        return 0;
    if (std::abs(dx) * 2 < std::abs(dy) * 3)
        return 0; // Reject primarily vertical motion.
    return dx < 0 ? 1 : -1;
}

void touch_navigation_event(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED)
        return;

    auto *manager = static_cast<ScreenManager *>(lv_event_get_user_data(event));
    lv_indev_t *indev = lv_indev_get_act();
    if (!manager || !indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
        return;

    lv_point_t point { };
    lv_indev_get_point(indev, &point);
    const uint32_t now = lv_tick_get();

    if (code == LV_EVENT_PRESSED)
    {
        touch_tracking.device = indev;
        touch_tracking.origin = point;
        touch_tracking.last = point;
        touch_tracking.began_at = now;
        touch_tracking.last_trace_at = now;
        touch_tracking.tracking = true;
        DBG_LOGI(TAG, "Touch DOWN x=%ld y=%ld", static_cast<long>(point.x), static_cast<long>(point.y));
        return;
    }

    if (!touch_tracking.tracking || touch_tracking.device != indev)
        return;

    if (code == LV_EVENT_PRESSING)
    {
        touch_tracking.last = point;

        //ESP_LOGI(TAG, "Touch PRESSING x=%ld y=%ld", static_cast<long>(point.x), static_cast<long>(point.y));

        return;

        // touch_tracking.last = point;
        // const int32_t dx = static_cast<int32_t>(point.x) - touch_tracking.origin.x;
        // const int32_t dy = static_cast<int32_t>(point.y) - touch_tracking.origin.y;
        // if (now - touch_tracking.last_trace_at >= 100U &&
        //     (std::abs(dx) >= 10 || std::abs(dy) >= 10))
        // {
        //     ESP_LOGI(TAG, "Touch MOVE x=%ld y=%ld dx=%ld dy=%ld",
        //              static_cast<long>(point.x), static_cast<long>(point.y),
        //              static_cast<long>(dx), static_cast<long>(dy));
        //     touch_tracking.last_trace_at = now;
        // }
        // return;
    }

    // On RELEASED, use the last PRESSED/MOVING point.  Some touchscreen
    // drivers do not populate a new coordinate for their release sample.
    touch_tracking.tracking = false;
    const int32_t dx = touch_tracking.last.x - touch_tracking.origin.x;
    const int32_t dy = touch_tracking.last.y - touch_tracking.origin.y;
    const uint32_t elapsed = now - touch_tracking.began_at;
    const int direction = swipe_direction(dx, dy, elapsed);

    //ESP_LOGI(TAG, "Touch UP dx=%ld dy=%ld elapsed=%lu ms direction=%d", static_cast<long>(dx), static_cast<long>(dy), static_cast<unsigned long>(elapsed), direction);

    // Settings has dropdowns/sliders: only allow a swipe starting in its
    // header or at the screen edge, so adjusting a control won't navigate.
    if (manager->current() == ScreenID::SETTINGS && touch_tracking.origin.y > 28 && touch_tracking.origin.x > 40 && touch_tracking.origin.x < 280)
        return;

    if (direction > 0)
    {
        DBG_LOGI(TAG, "Touch swipe LEFT -> next screen");
        manager->next();
    }
    else if (direction < 0)
    {
        DBG_LOGI(TAG, "Touch swipe RIGHT -> previous screen");
        manager->previous();
    }
}

// void register_touch_navigation(ScreenManager *manager)
// {
//     unsigned pointers = 0;
//     for (lv_indev_t *indev = lv_indev_get_next(nullptr); indev != nullptr; indev = lv_indev_get_next(indev))
//     {
//         if (lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
//             continue;
//         lv_indev_add_event_cb(indev, touch_navigation_event, LV_EVENT_ALL, manager);
//         ++pointers;
//     }
//     ESP_LOGI(TAG, "Pointer input devices found: %u", pointers);
//     if (pointers == 0)
//         ESP_LOGE(TAG, "No LVGL pointer registered; initialize touch first");
// }

void register_screen_touch_navigation(lv_obj_t *screen, ScreenManager *manager)
{
    if (!screen || !manager)
        return;

    lv_obj_add_event_cb(screen, touch_navigation_event, LV_EVENT_PRESSED, manager);

    lv_obj_add_event_cb(screen, touch_navigation_event, LV_EVENT_PRESSING, manager);

    lv_obj_add_event_cb(screen, touch_navigation_event, LV_EVENT_RELEASED, manager);
}

// Conversion is safe even for long-running trips.
uint32_t seconds_to_ui(double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0.0)
        return 0;
    if (seconds >= static_cast<double>(UINT32_MAX))
        return UINT32_MAX;
    return static_cast<uint32_t>(seconds);
}

float ui_float(double value)
{
    if (!std::isfinite(value))
        return std::numeric_limits<float>::quiet_NaN();
    return static_cast<float>(value);
}
} // namespace

ScreenManager::ScreenManager(ThemeManager &theme_manager)
    : classic_dashboard_(theme_manager), race_dashboard_(theme_manager), fuel_(theme_manager), dtc_(theme_manager), engine_(theme_manager), graphs_(theme_manager), statistics_(theme_manager), connections_(theme_manager),
      settings_(theme_manager), mixture_(theme_manager), performance_(theme_manager), datalogger_(theme_manager), maintenance_(theme_manager), battery_(theme_manager),
      theme_manager_(theme_manager)
{
}

void ScreenManager::init(ScreenID start)
{
    // Only the dashboard stays in RAM; every other page is built when it is
    // opened and freed when it is left (see show()), so the LVGL pool holds
    // at most the dashboard plus one page.
    dashboard_->create();
    // Top layer: drawn over every screen, created after the splash is gone.
    header_status_.create(theme_manager_.get_theme());
    // Before the alarm banner: an engine alarm must draw over a reminder.
    notice_.create(theme_manager_.get_theme(), on_notice_dismissed, this);
    maintenance_.attach(analytics_ ? &analytics_->maintenance() : nullptr);
    alarm_banner_.create(theme_manager_.get_theme(), [](void *ctx) {
        if (ctx) static_cast<VehicleAnalytics *>(ctx)->acknowledge_alarms();
    }, analytics_);
    header_status_.set_marker_callback([](void *ctx) {
        if (ctx) static_cast<VehicleAnalytics *>(ctx)->add_marker();
    }, analytics_);
    mixture_.set_reset_callback([](void *ctx) {
        if (ctx) static_cast<VehicleAnalytics *>(ctx)->reset_mixture();
    }, analytics_);
    performance_.set_reset_callback([](void *ctx) {
        if (ctx) static_cast<VehicleAnalytics *>(ctx)->reset_performance();
    }, analytics_);
    datalogger_.set_action_callback([](DataloggerScreen::Action action, void *ctx) {
        auto *a = static_cast<VehicleAnalytics *>(ctx);
        if (!a) return;
        switch (action) {
            case DataloggerScreen::Action::START:  a->start_logging(); break;
            case DataloggerScreen::Action::STOP:   a->stop_logging(); break;
            case DataloggerScreen::Action::MARK:   a->add_marker(); break;
            case DataloggerScreen::Action::EXPORT: a->export_logs(); break;
            case DataloggerScreen::Action::RAW_ON:  a->set_raw_logging(true); break;
            case DataloggerScreen::Action::RAW_OFF: a->set_raw_logging(false); break;
        }
    }, analytics_);

    lv_obj_t *dash = dashboard_->get_screen();
    if (!dash)
    {
        ESP_LOGE(TAG, "Failed to create the dashboard");
        return;
    }
    prepare_navigation_tree(dash, true);
    register_screen_touch_navigation(dash, this);

    if (order_count_ == 0)
        set_page_layout(CorsairSettings { });
    current_screen_ = ScreenID::DASHBOARD;
    show(ScreenID::DASHBOARD);
    if (start != ScreenID::DASHBOARD && is_visible(start))
        show(start);
    if (!last_page_timer_)
        last_page_timer_ = lv_timer_create(on_last_page_timer, 1000, this);
}

void ScreenManager::set_page_layout(const CorsairSettings &settings)
{
    CorsairSettings s = settings;
    s.sanitize();
    hidden_ = s.hidden_pages;
    resume_last_ = s.resume_last_page;
    select_dashboard(s.dashboard_style);
    order_count_ = 0;
    for (uint8_t page : s.page_order)
        if (!(hidden_ & (1U << page)))
            order_[order_count_++] = static_cast<ScreenID>(page);
    // The page on screen was just hidden: go home (Settings itself never is).
    if (dashboard_->get_screen() && !is_visible(current_screen_))
        show(ScreenID::DASHBOARD);
}

// Swaps the main page layout. The new one is built by show() the next time
// the dashboard opens (at once if it is on screen now).
void ScreenManager::select_dashboard(CorsairSettings::DashboardStyle style)
{
    DashboardView *next = style == CorsairSettings::DashboardStyle::RACE
                              ? static_cast<DashboardView *>(&race_dashboard_)
                              : static_cast<DashboardView *>(&classic_dashboard_);
    if (next == dashboard_)
        return;
    const bool on_screen = current_screen_ == ScreenID::DASHBOARD && dashboard_->get_screen();
    dashboard_->destroy(); // asynchronous: safe even if it is the active screen
    dashboard_ = next;
    if (on_screen)
        show(ScreenID::DASHBOARD);
}

bool ScreenManager::is_visible(ScreenID page) const
{
    const auto id = static_cast<uint8_t>(page);
    return id < PageLayout::COUNT && !(hidden_ & (1U << id));
}

void ScreenManager::set_last_page_callback(LastPageCallback callback, void *context, ScreenID saved)
{
    last_page_callback_ = callback;
    last_page_context_ = context;
    saved_last_page_ = saved;
}

// Persists the page only once it has stayed on screen for a while, so
// swiping through pages does not write flash at every step.
void ScreenManager::on_last_page_timer(lv_timer_t *timer)
{
    auto *self = static_cast<ScreenManager *>(lv_timer_get_user_data(timer));
    if (!self || !self->resume_last_ || !self->last_page_callback_)
        return;
    if (self->current_screen_ == self->saved_last_page_ || lv_tick_elaps(self->shown_at_) < LAST_PAGE_SETTLE_MS)
        return;
    self->saved_last_page_ = self->current_screen_;
    self->last_page_callback_(self->current_screen_, self->last_page_context_);
}

const char *ScreenManager::name_of(ScreenID id)
{
    switch (id)
    {
        case ScreenID::DASHBOARD:   return "DASHBOARD";
        case ScreenID::FUEL:        return "FUEL";
        case ScreenID::DTC:         return "DTC";
        case ScreenID::ENGINE:      return "ENGINE";
        case ScreenID::MIXTURE:     return "MIXTURE";
        case ScreenID::GRAPHS:      return "GRAPHS";
        case ScreenID::PERFORMANCE: return "PERFORMANCE";
        case ScreenID::DATALOGGER:  return "DATALOGGER";
        case ScreenID::STATISTICS:  return "STATISTICS";
        case ScreenID::MAINTENANCE: return "MAINTENANCE";
        case ScreenID::BATTERY:     return "BATTERY";
        case ScreenID::COUNT:       break;
        case ScreenID::CONNECTIONS: return "CONNECTIONS";
        case ScreenID::SETTINGS:    return "SETTINGS";
    }
    return "UNKNOWN";
}

lv_obj_t *ScreenManager::screen_of(ScreenID id) const
{
    switch (id)
    {
        case ScreenID::DASHBOARD:   return dashboard_->get_screen();
        case ScreenID::FUEL:        return fuel_.get_screen();
        case ScreenID::DTC:         return dtc_.get_screen();
        case ScreenID::ENGINE:      return engine_.get_screen();
        case ScreenID::MIXTURE:     return mixture_.get_screen();
        case ScreenID::GRAPHS:      return graphs_.get_screen();
        case ScreenID::PERFORMANCE: return performance_.get_screen();
        case ScreenID::DATALOGGER:  return datalogger_.get_screen();
        case ScreenID::STATISTICS:  return statistics_.get_screen();
        case ScreenID::MAINTENANCE: return maintenance_.get_screen();
        case ScreenID::BATTERY:     return battery_.get_screen();
        case ScreenID::COUNT:       break;
        case ScreenID::CONNECTIONS: return connections_.get_screen();
        case ScreenID::SETTINGS:    return settings_.get_screen();
    }
    return nullptr;
}

void ScreenManager::create_screen(ScreenID id)
{
    switch (id)
    {
        case ScreenID::DASHBOARD:   dashboard_->create(); break;
        case ScreenID::FUEL:        fuel_.create(); break;
        case ScreenID::DTC:         dtc_.create(); break;
        case ScreenID::ENGINE:      engine_.create(); break;
        case ScreenID::MIXTURE:     mixture_.create(); break;
        case ScreenID::GRAPHS:      graphs_.create(); break;
        case ScreenID::PERFORMANCE: performance_.create(); break;
        case ScreenID::DATALOGGER:  datalogger_.create(); break;
        case ScreenID::STATISTICS:  statistics_.create(); break;
        case ScreenID::MAINTENANCE: maintenance_.create(); break;
        case ScreenID::BATTERY:     battery_.create(); break;
        case ScreenID::COUNT:       break;
        case ScreenID::CONNECTIONS: connections_.create(); break;
        case ScreenID::SETTINGS:    settings_.create(); break;
    }
}

void ScreenManager::destroy_screen(ScreenID id)
{
    switch (id)
    {
        case ScreenID::DASHBOARD:   break; // resident: boot target and most used page
        case ScreenID::FUEL:        fuel_.destroy(); break;
        case ScreenID::DTC:         dtc_.destroy(); break;
        case ScreenID::ENGINE:      engine_.destroy(); break;
        case ScreenID::MIXTURE:     mixture_.destroy(); break;
        case ScreenID::GRAPHS:      graphs_.destroy(); break;
        case ScreenID::PERFORMANCE: performance_.destroy(); break;
        case ScreenID::DATALOGGER:  datalogger_.destroy(); break;
        case ScreenID::STATISTICS:  statistics_.destroy(); break;
        case ScreenID::MAINTENANCE: maintenance_.destroy(); break;
        case ScreenID::BATTERY:     battery_.destroy(); break;
        case ScreenID::COUNT:       break;
        case ScreenID::CONNECTIONS: connections_.destroy(); break;
        case ScreenID::SETTINGS:    settings_.destroy(); break;
    }
}

void ScreenManager::show(ScreenID screen)
{
    const ScreenID previous = current_screen_;
    const char *name = name_of(screen);
    lv_obj_t *target = screen_of(screen);
    const bool created_now = target == nullptr;

    if (!target)
    {
        // Normally the pool holds just the dashboard and one page; this is a
        // last-resort guard, logged with the numbers needed to tune it.
        lv_mem_monitor_t mem { };
        lv_mem_monitor(&mem);
        if (mem.free_biggest_size < MIN_FREE_TO_CREATE)
        {
            ESP_LOGE(TAG, "Low LVGL memory; %s not created (free=%zu largest=%zu)", name,
                     mem.free_size, mem.free_biggest_size);
            return;
        }
        create_screen(screen);
        target = screen_of(screen);
        if (!target)
        {
            ESP_LOGE(TAG, "Unable to open %s", name);
            return;
        }
    }

    // A full-height dashboard of non-scrollable cards should not intercept
    // horizontal navigation as scroll. Preserve scrolling inside Settings
    // widgets (dropdowns) but never scroll the Settings root screen.
    const bool informational_screen = (screen != ScreenID::SETTINGS);
    prepare_navigation_tree(target, informational_screen);
    if (!informational_screen)
        lv_obj_remove_flag(target, LV_OBJ_FLAG_SCROLLABLE);

    if (created_now)
        register_screen_touch_navigation(target, this);

    if (lv_screen_active() != target)
        lv_screen_load(target);
    current_screen_ = screen;
    shown_at_ = lv_tick_get();

    // Free the page we just left. destroy() deletes asynchronously: this
    // usually runs inside that page's own touch (swipe) event.
    if (previous != screen)
        destroy_screen(previous);

    if (CORSAIR_DEBUG_MODE)
    {
        lv_mem_monitor_t mem { };
        lv_mem_monitor(&mem);
        DBG_LOGI(TAG, "Showing %s (LVGL free=%zu largest=%zu used=%u%%)", name, mem.free_size,
                 mem.free_biggest_size, static_cast<unsigned>(mem.used_pct));
    }
}

// Swipe through the visible pages in the configured order (left = next).
// A page that is on screen but not in the list (just hidden) counts as
// position 0, the dashboard.
void ScreenManager::next()
{
    if (order_count_ == 0)
        return;
    std::size_t i = 0;
    while (i < order_count_ && order_[i] != current_screen_) ++i;
    show(order_[(i < order_count_ ? i + 1 : 1) % order_count_]);
}

void ScreenManager::previous()
{
    if (order_count_ == 0)
        return;
    std::size_t i = 0;
    while (i < order_count_ && order_[i] != current_screen_) ++i;
    if (i >= order_count_) i = 0;
    show(order_[(i + order_count_ - 1) % order_count_]);
}

ScreenID ScreenManager::current() const { return current_screen_; }

void ScreenManager::update_telemetry(const EcuMeasurements &measurements)
{
    if (current_screen_ == ScreenID::DASHBOARD && dashboard_->get_screen())
        dashboard_->update(measurements);
}

void ScreenManager::update_dashboard(const EcuMeasurements &measurements) { update_telemetry(measurements); }

void ScreenManager::update_dashboard(const Datalink::EcuTelemetryData &data)
{
    EcuMeasurements decoded { };
    if (EcuDecoder::decode(data, decoded))
        update_telemetry(decoded);
}

void ScreenManager::update_header_status(const VehicleStatus &status)
{
    header_status_.update(status, theme_manager_.get_theme());
}

void ScreenManager::update_alarms(const VehicleAnalytics::AlarmState &alarms, bool online)
{
    const Theme &t = theme_manager_.get_theme();
    const uint8_t pending = online ? alarms.unacknowledged : 0;
    if (pending == 0)
    {
        alarm_banner_.show(nullptr, 0, t);
        return;
    }
    // Name the most important pending alarm (lowest bit), count the rest.
    unsigned others = 0;
    const char *text = nullptr;
    char line[48];
    for (std::size_t i = 0; i < AlarmMonitor::COUNT; ++i)
    {
        const auto alarm = static_cast<AlarmMonitor::Alarm>(i);
        if (!(pending & AlarmMonitor::bit(alarm))) continue;
        if (text) { ++others; continue; }
        char value[16];
        if (AlarmMonitor::describe(alarm, alarms.values, value, sizeof(value)))
            std::snprintf(line, sizeof(line), "%s  %s", AlarmMonitor::name(alarm), value);
        else
            std::snprintf(line, sizeof(line), "%s", AlarmMonitor::name(alarm));
        text = line;
    }
    alarm_banner_.show(text, others, t);
}

void ScreenManager::update_mixture(const MixtureMap::Grid &grid, int live_cell)
{
    if (current_screen_ == ScreenID::MIXTURE && mixture_.get_screen())
        mixture_.update(grid, live_cell);
}

void ScreenManager::update_performance(const PerformanceTimer::Snapshot &snapshot, bool online)
{
    if (current_screen_ == ScreenID::PERFORMANCE && performance_.get_screen())
        performance_.update(snapshot, online);
}

void ScreenManager::update_datalogger(const DataLogger::Status &status, bool online)
{
    if (current_screen_ == ScreenID::DATALOGGER && datalogger_.get_screen())
        datalogger_.update(status, online);
}

void ScreenManager::update_log_history(const DataLogger::Status &status)
{
    log_sessions_ = status.total_sessions;
    if (status.recent_version == log_history_version_)
        return;
    log_history_version_ = status.recent_version;
    // Stored on the Statistics page even before it is first opened.
    std::array<TripRecord, DataLogger::MAX_RECORDS> records { };
    for (std::size_t i = 0; i < status.recent_count; ++i)
    {
        std::snprintf(records[i].name, sizeof(records[i].name), "Sessao %lu",
                      static_cast<unsigned long>(status.recent[i].number));
        records[i].distance_km = status.recent[i].distance_km;
        records[i].duration_seconds = status.recent[i].duration_s;
    }
    statistics_.set_trip_records(records.data(), status.recent_count);
}

void ScreenManager::update_maintenance(const MaintenanceService::Snapshot &s)
{
    maintenance_data_ = s;
    if (current_screen_ != ScreenID::MAINTENANCE)
        return;
    // Looking at the page counts as seeing the reminder.
    if (s.pending_mask && analytics_)
        analytics_->maintenance().acknowledge();
    maintenance_data_.pending_mask = 0;
    if (maintenance_.get_screen())
        maintenance_.update(s);
}

void ScreenManager::update_battery(const BatteryMonitor::Snapshot &s, bool online)
{
    BatteryMonitor::Snapshot shown = s;
    if (current_screen_ == ScreenID::BATTERY)
    {
        if (s.pending && analytics_)
            analytics_->acknowledge_battery();
        shown.pending = 0;
        if (battery_.get_screen())
            battery_.update(s, online);
    }
    render_notice(shown);
}

// One strip, most urgent first: battery / charging, then maintenance.
void ScreenManager::render_notice(const BatteryMonitor::Snapshot &b)
{
    const Theme &t = theme_manager_.get_theme();
    char line[56];
    using V = BatteryMonitor::Verdict;

    if (b.pending)
    {
        notice_source_ = NoticeSource::BATTERY;
        const bool both = (b.pending & BatteryMonitor::WARN_BATTERY) && (b.pending & BatteryMonitor::WARN_CHARGING);
        bool urgent = true;
        if (b.pending & BatteryMonitor::WARN_BATTERY)
        {
            const float crank = b.history_count > 0 ? b.history[0].crank_min_v : NAN;
            if (b.crank == V::WEAK || b.crank == V::BAD)
            {
                std::snprintf(line, sizeof(line), "BATERIA FRACA: partida %.1f V", static_cast<double>(crank));
                urgent = b.crank == V::BAD;
            }
            else
                std::snprintf(line, sizeof(line), "BATERIA BAIXA: %.1f V em repouso", static_cast<double>(b.resting_v));
        }
        else if (b.charging == V::HIGH)
            std::snprintf(line, sizeof(line), "CARGA ALTA: %.1f V", static_cast<double>(b.charging_v));
        else
            std::snprintf(line, sizeof(line), "BATERIA NAO CARREGA: %.1f V", static_cast<double>(b.charging_v));
        notice_.show(line, both ? 1U : 0U, urgent, t);
        return;
    }

    const MaintenanceService::Snapshot &m = maintenance_data_;
    if (m.pending_mask == 0)
    {
        notice_source_ = NoticeSource::NONE;
        notice_.show(nullptr, 0, false, t);
        return;
    }
    // Name the most urgent pending item, count the rest.
    int best = -1;
    Maintenance::Status best_status { };
    unsigned pending = 0;
    for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
    {
        if (!(m.pending_mask & (1U << i)))
            continue;
        ++pending;
        const Maintenance::Status st = Maintenance::evaluate(m.items[i], m.odometer_km);
        if (best < 0 || st.remaining_km < best_status.remaining_km)
        {
            best = static_cast<int>(i);
            best_status = st;
        }
    }
    const long long km = best_status.remaining_km < 0 ? -best_status.remaining_km : best_status.remaining_km;
    const bool overdue = best_status.state == Maintenance::State::OVERDUE;
    std::snprintf(line, sizeof(line), overdue ? "%s: vencido +%lld km" : "%s: faltam %lld km",
                  Maintenance::name(m.items[best].kind), km);
    notice_source_ = NoticeSource::MAINTENANCE;
    notice_.show(line, pending - 1, overdue, t);
}

void ScreenManager::on_notice_dismissed(void *context)
{
    auto *self = static_cast<ScreenManager *>(context);
    if (!self || !self->analytics_)
        return;
    if (self->notice_source_ == NoticeSource::BATTERY)
        self->analytics_->acknowledge_battery();
    else if (self->notice_source_ == NoticeSource::MAINTENANCE)
        self->analytics_->maintenance().acknowledge();
}

void ScreenManager::update_fuel(const Datalink::EcuTelemetryData &data)
{
    // Kept for existing callers. No accumulator here: the definitive
    // UI update uses update_trip(snapshot) from TelemetryRefresh.
    (void)data;
}

void ScreenManager::update_trip(const FuelTripSnapshot &s)
{
    const auto &stats = s.trip;
    const float invalid = std::numeric_limits<float>::quiet_NaN();

    if (current_screen_ == ScreenID::FUEL && fuel_.get_screen())
    {
        // No tank-level sensor: show fuel CONSUMED on this trip instead of
        // the remaining level; range stays unavailable.
        fuel_.update(UINT16_MAX,
            s.calibrated ? ui_float(stats.fuel_used_l) : invalid,
            (s.calibrated && stats.fuel_coverage_percent >= 95.0) ? ui_float(stats.average_consumption_kml) : invalid,
            (s.calibrated && s.telemetry_fresh) ? s.instant_kml : invalid,
            tank_capacity_l_,
            ui_float(stats.distance_km), s.telemetry_fresh ? s.injector_pulse_ms : invalid, seconds_to_ui(stats.engine_running_seconds));
        fuel_.set_fuel_rate((s.calibrated && s.telemetry_fresh) ? s.fuel_lph : invalid);
    }

    if (current_screen_ == ScreenID::DASHBOARD && dashboard_->get_screen())
        dashboard_->set_consumption((s.calibrated && s.telemetry_fresh) ? s.instant_kml : invalid,
                                   (s.calibrated && s.telemetry_fresh) ? s.fuel_lph : invalid);

    if (current_screen_ == ScreenID::STATISTICS && statistics_.get_screen())
    {
        TripStatistics ui { };
        ui.total_distance_km = ui_float(stats.distance_km);
        ui.average_speed_kmh = ui_float(stats.average_speed_kmh);
        ui.estimated_consumption_kml = ui_float(stats.average_consumption_kml);
        ui.estimated_fuel_liters = (s.calibrated && stats.fuel_coverage_percent > 0.0) ? ui_float(stats.fuel_used_l) : invalid;
        ui.engine_running_seconds = seconds_to_ui(stats.engine_running_seconds);
        ui.engine_time_valid = stats.rpm_coverage_percent > 0.0;
        ui.moving_seconds = seconds_to_ui(stats.moving_seconds);
        ui.moving_average_speed_kmh = ui_float(stats.moving_average_speed_kmh);
        ui.fuel_coverage_percent = ui_float(stats.fuel_coverage_percent);
        ui.trip_count = log_sessions_;          // datalogger sessions recorded
        ui.trip_count_valid = log_sessions_ > 0;
        statistics_.update(ui);
    }
}

void ScreenManager::update_dtc_raw(
    const Datalink::EcuTelemetryData &data
)
{
    if (current_screen_ != ScreenID::DTC ||
        !dtc_.get_screen())
    {
        return;
    }

    DtcRawFlags::Bytes flags{};

    if (DtcRawFlags::extract(data, flags))
    {
        dtc_.show_fault_bytes(flags);
    }
    else
    {
        dtc_.show_unavailable();
    }
}

void ScreenManager::update_engine(const Datalink::EcuTelemetryData *raw, const EcuMeasurements *m)
{
    if (current_screen_ != ScreenID::ENGINE || !engine_.get_screen())
        return;

    // Below this the engine is cranking or stopped (raw RPM is x25).
    constexpr uint16_t RUNNING_RPM = 400;

    EngineData data { };
    data.ecu_online = raw != nullptr;
    data.telemetry_fresh = raw != nullptr && m != nullptr;

    if (data.telemetry_fresh)
    {
        data.ignition_advance_deg = m->ign_adv;
        data.iac_steps = m->iac;
        data.baro_kpa = m->atm_pressure * 100.0f; // decoder returns bar
        data.intake_temp_c = m->air_temp;
        data.engine_running = m->rpm >= RUNNING_RPM;

        // Not in EcuMeasurements: raw closed-loop trims, 128 = no correction.
        data.o2_integrator = static_cast<float>(m->o2_integrator); // byte 14
        data.blm = static_cast<float>(m->blm);                     // byte 16 (15 is the cell number)
    }

    engine_.update(data);
}


void ScreenManager::update_connections(const ConnectionStatus &status)
{
    if (current_screen_ == ScreenID::CONNECTIONS && connections_.get_screen())
        connections_.update(status);
}

void ScreenManager::push_graph_sample(const EcuMeasurements *m)
{
    GraphSample sample { }; // all NaN = gap
    if (m != nullptr)
    {
        sample.rpm = static_cast<float>(m->rpm);
        sample.desired_rpm = static_cast<float>(m->desired_rpm);
        sample.coolant_c = m->coolant;
        sample.map_kpa = m->map * 100.0f; // decoder returns bar
        sample.tps_percent = m->throttle;
        sample.oxygen_v = m->oxygen;
        sample.battery_v = m->battery_voltage;
    }
    graphs_.push_sample(sample, current_screen_ == ScreenID::GRAPHS);
}


void ScreenManager::update_dashboard_link(bool online)
{
    if (current_screen_ == ScreenID::DASHBOARD && dashboard_->get_screen())
        dashboard_->set_online(online);
}
