#include "telemetry_refresh.hpp"

#include <cstdint>
#include <cstdio>

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "dtc_capture.hpp"
#include "dtc_raw_flags.hpp"
#include "esp_timer.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "TELEMETRY_REFRESH";

namespace {
void format_mac(char (&out)[18], const uint8_t *mac)
{
    std::snprintf(out, sizeof(out), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

ConnectionStatus to_connection_status(const TelemetryManager::LinkStats &link, bool measurements_valid)
{
    ConnectionStatus s { };
    s.espnow_online = link.connected;
    s.ecu_online = link.connected && measurements_valid;
    s.last_frame_age_ms = link.last_packet_age_ms;
    s.received_packets = link.received_packets;
    s.dropped_packets = link.dropped_packets;
    s.rejected_packets = link.rejected_packets;
    s.vehicle_peer_known = link.vehicle_peer_registered;
    s.dashboard_peer_known = link.dashboard_mac_valid;
    format_mac(s.vehicle_mac, link.vehicle_mac);
    if (link.dashboard_mac_valid)
        format_mac(s.dashboard_mac, link.dashboard_mac);
    return s;
}

VehicleStatus to_vehicle_status(const EcuMeasurements &m, bool measurements_valid,
                                const Datalink::EcuTelemetryData &raw, bool raw_valid)
{
    VehicleStatus s { };
    s.online = measurements_valid;
    if (measurements_valid)
    {
        s.fan_known = m.fan_known;
        s.fan_on = m.fan_on;
        s.fuel_pump_known = m.fuel_pump_known;
        s.fuel_pump_on = m.fuel_pump_on;
    }
    DtcRawFlags::Bytes flags { };
    if (raw_valid && DtcRawFlags::extract(raw, flags))
    {
        s.faults_known = true;
        for (uint8_t b : flags)
            s.faults_present |= b != 0;
    }
    return s;
}

// Logs ECU status bytes 31/32 whenever they change, to confirm the fan and
// fuel pump bits (EcuStatusBits in ecu_decoder.hpp) on the car.
void log_status_flags(const EcuMeasurements &m)
{
    static bool seen = false;
    static uint8_t last_31 = 0;
    static uint8_t last_32 = 0;
    if (seen && m.status_flags_31 == last_31 && m.status_flags_32 == last_32)
        return;
    const auto bits = [](uint8_t v, char (&out)[9]) {
        for (int i = 0; i < 8; ++i)
            out[i] = (v & (0x80 >> i)) ? '1' : '0';
        out[8] = '\0';
    };
    char b31[9];
    char b32[9];
    bits(m.status_flags_31, b31);
    bits(m.status_flags_32, b32);
    DBG_LOGI("ECU_FLAGS", "31=0x%02X (%s) 32=0x%02X (%s) changed=0x%02X/0x%02X rpm=%u coolant=%.0f",
             m.status_flags_31, b31, m.status_flags_32, b32,
             static_cast<unsigned>(seen ? (m.status_flags_31 ^ last_31) : 0),
             static_cast<unsigned>(seen ? (m.status_flags_32 ^ last_32) : 0),
             static_cast<unsigned>(m.rpm), static_cast<double>(m.coolant));
    seen = true;
    last_31 = m.status_flags_31;
    last_32 = m.status_flags_32;
}
} // namespace

esp_err_t TelemetryRefresh::start()
{
    if (task_ != nullptr)
        return ESP_ERR_INVALID_STATE;

    if (xTaskCreate(&TelemetryRefresh::task_entry, "telemetry_ui", 6144, this, 4, &task_) != pdPASS)
    {
        task_ = nullptr;
        return ESP_FAIL;
    }

    DBG_LOGI(TAG, "Telemetry UI task created");
    return ESP_OK;
}

void TelemetryRefresh::task_entry(void *arg)
{
    static_cast<TelemetryRefresh *>(arg)->run();
    vTaskDelete(nullptr);
}

void TelemetryRefresh::run()
{
    DBG_LOGI(TAG, "Telemetry UI task running");

    constexpr uint32_t REFRESH_MS = 250;
    constexpr uint32_t LOCK_TIMEOUT_MS = 20;

    const TickType_t refresh_ticks = pdMS_TO_TICKS(REFRESH_MS);
    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_status = last_wake;

    uint32_t successful_updates = 0;
    uint32_t lock_failures = 0;
    uint32_t missing_snapshots = 0;
    uint32_t graph_tick = 0;

    while (true)
    {
        // Capture all data BEFORE acquiring the LVGL lock.
        EcuMeasurements measurements { };
        const bool measurements_valid = telemetry_.get_measurements(measurements);

        FuelTripSnapshot trip { };
        const bool trip_available = telemetry_.get_fuel_trip_snapshot(trip);

        Datalink::EcuTelemetryData raw { };
        const bool raw_valid = telemetry_.get_snapshot(raw);

        if (!measurements_valid && !trip_available && !raw_valid)
            ++missing_snapshots;

        if (measurements_valid)
            log_status_flags(measurements);
        VehicleStatus vehicle = to_vehicle_status(measurements, measurements_valid, raw, raw_valid);

        // Analytics: link-loss check + copies for the UI, all before the lock.
        analytics_.poll(esp_timer_get_time());
        const VehicleAnalytics::AlarmState alarms = analytics_.alarms();
        const DataLogger::Status log = analytics_.logger();
        const MaintenanceService::Snapshot maintenance = analytics_.maintenance().snapshot();
        const FuelTank::Snapshot tank = analytics_.fuel_tank().snapshot();
        const BatteryMonitor::Snapshot battery = analytics_.battery();
        vehicle.alarm_active = measurements_valid && alarms.active != 0;
        vehicle.recording = log.recording;
        vehicle.log_on_flash = log.state == DataLogger::State::EXPORTING; // amber while saving to SD
        vehicle.log_error = log.last_result == DataLogger::Result::FLASH_FULL ||
                            log.last_result == DataLogger::Result::FLASH_ERROR ||
                            log.last_result == DataLogger::Result::WRITE_ERROR;
        const ScreenID visible = screens_.current();
        static MixtureMap::Grid grid; // 768 B: keep it off this task's stack
        int live_cell = -1;
        if (visible == ScreenID::MIXTURE)
            analytics_.mixture(grid, live_cell);
        PerformanceTimer::Snapshot performance { };
        if (visible == ScreenID::PERFORMANCE)
            performance = analytics_.performance();

        TelemetryManager::LinkStats link { };
        const bool link_valid = telemetry_.get_link_stats(link);

        // Graph history: one sample every GraphsScreen::SAMPLE_MS.
        constexpr uint32_t GRAPH_EVERY = GraphsScreen::SAMPLE_MS / REFRESH_MS;
        static_assert(GRAPH_EVERY >= 1, "graph sample period shorter than refresh");
        const bool push_graph = (++graph_tick % GRAPH_EVERY) == 0;

        // Screen navigation and all LVGL operations share this lock.
        // Keep the DTC refresh active even if the ECU is disconnected,
        // so the screen can display its unavailable state.
        bool clear_dtc_requested = false;

        if (lvgl_port_lock(LOCK_TIMEOUT_MS))
        {
            screens_.update_dashboard_link(measurements_valid);
            screens_.update_header_status(vehicle);
            screens_.update_alarms(alarms, measurements_valid);
            screens_.update_log_history(log);
            screens_.update_maintenance(maintenance);
            screens_.update_battery(battery, measurements_valid); // after maintenance: shared strip
            if (visible == ScreenID::MIXTURE)
                screens_.update_mixture(grid, live_cell);
            if (visible == ScreenID::PERFORMANCE)
                screens_.update_performance(performance, measurements_valid);
            if (visible == ScreenID::DATALOGGER)
                screens_.update_datalogger(log, measurements_valid);
            if (measurements_valid)
                screens_.update_telemetry(measurements);

            screens_.update_fuel_tank(tank);
            if (trip_available)
                screens_.update_trip(trip);

            if (push_graph)
                screens_.push_graph_sample(measurements_valid ? &measurements : nullptr);

            if (link_valid && screens_.current() == ScreenID::CONNECTIONS)
                screens_.update_connections(to_connection_status(link, measurements_valid));

            if (screens_.current() == ScreenID::ENGINE)
                screens_.update_engine(raw_valid ? &raw : nullptr, (raw_valid && measurements_valid) ? &measurements : nullptr);

            if (screens_.current() == ScreenID::DTC)
            {
                static DtcCapture dtc_capture;

                dtc_capture.observe(raw, measurements_valid, measurements_valid ? measurements.rpm : 0U);

                if (raw_valid)
                    screens_.update_dtc_raw(raw);
                else
                    screens_.dtc_screen().show_unavailable();
            }

            // Set by the LIMPAR button (LVGL task); sent below, unlocked.
            clear_dtc_requested = screens_.dtc_screen().take_clear_request();

            lvgl_port_unlock();
            ++successful_updates;
        }
        else
        {
            ++lock_failures;
        }

        // ESP-NOW send happens outside the LVGL lock.
        if (clear_dtc_requested && !telemetry_.request_dtc_clear())
        {
            if (lvgl_port_lock(LOCK_TIMEOUT_MS * 5))
            {
                screens_.dtc_screen().clear_request_failed();
                lvgl_port_unlock();
            }
        }

        const TickType_t now = xTaskGetTickCount();
        if ((now - last_status) >= pdMS_TO_TICKS(5000))
        {
            // ESP_LOGI(TAG,
            //     "UI: updates=%lu lock_fail=%lu no_data=%lu "
            //     "measurements=%d trip=%d raw=%d",
            //     static_cast<unsigned long>(successful_updates), static_cast<unsigned long>(lock_failures), static_cast<unsigned long>(missing_snapshots),
            //     static_cast<int>(measurements_valid), static_cast<int>(trip_available), static_cast<int>(raw_valid));

            successful_updates = 0;
            lock_failures = 0;
            missing_snapshots = 0;
            last_status = now;
        }

        // UI updates only. TripComputer accumulates on incoming packets.
        vTaskDelayUntil(&last_wake, refresh_ticks);
    }
}
