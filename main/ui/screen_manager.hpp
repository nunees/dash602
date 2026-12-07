#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "dashboard_screen.hpp"
#include "race_dashboard_screen.hpp"
#include "fuel_screen.hpp"
#include "dtc_screen.hpp"
#include "engine_screen.hpp"
#include "graphs_screen.hpp"
#include "statistics_screen.hpp"
#include "connections_screen.hpp"
#include "settings_screen.hpp"
#include "mixture_screen.hpp"
#include "performance_screen.hpp"
#include "datalogger_screen.hpp"
#include "maintenance_screen.hpp"
#include "battery_screen.hpp"
#include "alarm_banner.hpp"
#include "notice_banner.hpp"
#include "page_layout.hpp"
#include "corsair_settings.hpp"
#include "vehicle_analytics.hpp"
#include "theme_manager.hpp"
#include "datalink.hpp"
#include "ecu_decoder.hpp"
#include "fuel_trip_snapshot.hpp"
#include "header_status.hpp"

class ScreenManager
{
public:
    explicit ScreenManager(ThemeManager &theme_manager);

    using LastPageCallback = void (*)(ScreenID page, void *context);

    // All LVGL methods require LVGL task context or lvgl_port_lock().
    // `start` opens after the dashboard is built (resume last page).
    void init(ScreenID start = ScreenID::DASHBOARD);
    // Swipe order and hidden pages from Settings. Safe before init(); if the
    // current page becomes hidden, the dashboard is shown.
    void set_page_layout(const CorsairSettings &settings);
    bool is_visible(ScreenID page) const;
    // While resume_last_page is on: called once a page has stayed on screen
    // for LAST_PAGE_SETTLE_MS, to persist it. `saved` is what is stored now.
    void set_last_page_callback(LastPageCallback callback, void *context, ScreenID saved);
    void show(ScreenID screen);
    void next();
    void previous();
    ScreenID current() const;

    void update_telemetry(const EcuMeasurements &measurements);
    void update_dashboard(const EcuMeasurements &measurements);
    // Every refresh tick: blanks the dashboard when telemetry is not fresh.
    void update_dashboard_link(bool online);
    void update_dashboard(const Datalink::EcuTelemetryData &data); // compatibility
    void update_trip(const FuelTripSnapshot &trip);
    // Before update_trip(): the Fuel page shows level and range from it.
    void update_fuel_tank(const FuelTank::Snapshot &tank) { fuel_.set_tank(tank); }
    // Fan / fuel pump / check-engine / REC icons shown in every page header.
    void update_header_status(const VehicleStatus &status);

    // Datalogger, alarms, timers and mixture map. attach_analytics() wires
    // the touch actions (marker, acknowledge, resets); call it before init().
    void attach_analytics(VehicleAnalytics &analytics) { analytics_ = &analytics; }
    void update_alarms(const VehicleAnalytics::AlarmState &alarms, bool online);
    void update_mixture(const MixtureMap::Grid &grid, int live_cell);
    void update_performance(const PerformanceTimer::Snapshot &snapshot, bool online);
    void update_datalogger(const DataLogger::Status &status, bool online);
    // Session history for the Statistics page (VIAGENS tile + records).
    void update_log_history(const DataLogger::Status &status);
    // Maintenance page. Call before update_battery() each tick.
    void update_maintenance(const MaintenanceService::Snapshot &snapshot);
    // Battery page + the reminder strip (battery first, then maintenance).
    void update_battery(const BatteryMonitor::Snapshot &snapshot, bool online);

    // Old UI-side accumulation is removed intentionally. Do not call this
    // from TelemetryRefresh; fuel/trip is now owned by TelemetryManager.
    void update_fuel(const Datalink::EcuTelemetryData &data);
    void update_dtc_raw(const Datalink::EcuTelemetryData &data);

    // Engine screen. raw == nullptr means no live ESP-NOW link; measurements
    // == nullptr means the packet arrived but could not be decoded.
    void update_engine(const Datalink::EcuTelemetryData *raw, const EcuMeasurements *measurements);

    // Only redrawn while the Connections screen is visible.
    void update_connections(const ConnectionStatus &status);
    // Call every GraphsScreen::SAMPLE_MS; history is kept even while hidden.
    // measurements == nullptr records a gap.
    void push_graph_sample(const EcuMeasurements *measurements);

    DtcScreen &dtc_screen() { return dtc_; }
    SettingsScreen &settings_screen() { return settings_; }
    FuelScreen &fuel_screen() { return fuel_; }

    // Tank size used for the "Consumido" percentage on the Fuel screen.
    void set_tank_capacity(float liters) { tank_capacity_l_ = liters; }

private:
    ScreenID current_screen_ = ScreenID::DASHBOARD;

    // Both layouts exist as objects; only the selected one builds LVGL objects.
    DashboardScreen classic_dashboard_;
    RaceDashboardScreen race_dashboard_;
    DashboardView *dashboard_ = &classic_dashboard_;
    FuelScreen fuel_;
    DtcScreen dtc_;
    EngineScreen engine_;
    GraphsScreen graphs_;
    StatisticsScreen statistics_;
    ConnectionsScreen connections_;
    SettingsScreen settings_;
    MixtureScreen mixture_;
    PerformanceScreen performance_;
    DataloggerScreen datalogger_;
    MaintenanceScreen maintenance_;
    BatteryScreen battery_;
    HeaderStatus header_status_;
    NoticeBanner notice_;
    AlarmBanner alarm_banner_;
    VehicleAnalytics *analytics_ = nullptr;
    uint32_t log_sessions_ = 0;
    uint32_t log_history_version_ = UINT32_MAX;
    ThemeManager &theme_manager_;
    float tank_capacity_l_ = 46.0f;

    // ---- Page control ----
    std::array<ScreenID, PageLayout::COUNT> order_ { };   // visible pages, swipe order
    std::size_t order_count_ = 0;
    uint16_t hidden_ = 0;
    bool resume_last_ = false;
    LastPageCallback last_page_callback_ = nullptr;
    void *last_page_context_ = nullptr;
    ScreenID saved_last_page_ = ScreenID::DASHBOARD;
    uint32_t shown_at_ = 0;
    lv_timer_t *last_page_timer_ = nullptr;
    static constexpr uint32_t LAST_PAGE_SETTLE_MS = 5000;
    static void on_last_page_timer(lv_timer_t *timer);

    // ---- Reminder strip ----
    enum class NoticeSource : uint8_t { NONE, BATTERY, MAINTENANCE };
    NoticeSource notice_source_ = NoticeSource::NONE;
    MaintenanceService::Snapshot maintenance_data_ { };
    void render_notice(const BatteryMonitor::Snapshot &battery);
    static void on_notice_dismissed(void *context);

    // A page needs roughly 10-20 KB of the LVGL pool to be built.
    static constexpr size_t MIN_FREE_TO_CREATE = 12U * 1024U;
    static const char *name_of(ScreenID id);
    lv_obj_t *screen_of(ScreenID id) const;
    void create_screen(ScreenID id);
    void destroy_screen(ScreenID id);
    void select_dashboard(CorsairSettings::DashboardStyle style);

    static void gesture_callback(lv_event_t *event);
    void handle_gesture(lv_event_t *event);
};
