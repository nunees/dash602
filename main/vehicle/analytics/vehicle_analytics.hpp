#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "alarm_monitor.hpp"
#include "battery_monitor.hpp"
#include "data_logger.hpp"
#include "fuel_tank.hpp"
#include "maintenance_service.hpp"
#include "mixture_map.hpp"
#include "performance_timer.hpp"
#include "telemetry_frame.hpp"

// Everything derived from the live ECU stream: datalogger (started by hand),
// alarms, performance timers, the mixture / BLM map, the odometer that
// drives the maintenance schedule, the estimated fuel tank level and the
// battery / charging check.
//
// on_frame() runs on the TelemetryManager task; poll() on the UI refresh
// task. Both are serialized by one mutex. The getters return copies and
// are safe from any task (the UI reads them under the LVGL lock).
class VehicleAnalytics final : public FrameObserver
{
public:
    // The mixture map is saved once the engine has been off for
    // ENGINE_OFF_SAVE_S (before the key is likely turned off).
    static constexpr uint16_t RUNNING_RPM = 400;
    static constexpr int64_t ENGINE_OFF_SAVE_S = 5;
    static constexpr int64_t LINK_LOST_S = 3;

    esp_err_t start(DataLogger::SdAccess sd, bool sd_present);

    void on_frame(const TelemetryFrame &frame) override;
    // Every UI tick: detects a lost link (no frames arriving).
    void poll(int64_t now_us);

    // ---- UI actions (LVGL task) ----
    void start_logging() { logger_.request_start(); }
    void stop_logging() { logger_.request_stop(); }
    void export_logs() { logger_.request_export(); }
    void set_raw_logging(bool enabled) { logger_.request_raw(enabled); }
    void add_marker() { marker_pending_.store(true); }
    void acknowledge_alarms();
    void reset_performance();
    void reset_mixture();
    void acknowledge_battery();

    struct AlarmState
    {
        uint8_t active = 0;
        uint8_t unacknowledged = 0;
        EcuMeasurements values { }; // readings for the banner text
    };
    AlarmState alarms() const;
    PerformanceTimer::Snapshot performance() const;
    BatteryMonitor::Snapshot battery() const;
    void mixture(MixtureMap::Grid &grid, int &live_cell) const;
    DataLogger::Status logger() const { return logger_.status(); }
    // Thread-safe on its own; not guarded by this class's mutex.
    MaintenanceService &maintenance() { return maintenance_; }
    FuelTank &fuel_tank() { return fuel_tank_; }

private:
    void load_persisted();
    void save_performance();
    void save_mixture();
    void save_battery();

    mutable std::mutex lock_;
    DataLogger logger_;
    AlarmMonitor alarm_monitor_;
    PerformanceTimer performance_;
    MixtureMap mixture_;
    BatteryMonitor battery_;
    MaintenanceService maintenance_;
    FuelTank fuel_tank_;

    std::atomic<bool> marker_pending_ { false };
    bool engine_running_ = false;
    int64_t last_frame_us_ = 0;
    int64_t last_running_us_ = 0;
    bool link_lost_ = true;
    uint8_t unacknowledged_ = 0;
    EcuMeasurements last_values_ { };
    bool mixture_dirty_ = false;
};
