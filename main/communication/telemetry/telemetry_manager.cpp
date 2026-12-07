#include "telemetry_manager.hpp"


#include <cstring>
#include <cmath>
#include <limits>
#include "esp_timer.h"
#include "esp_wifi.h"
#include "ecu_decoder.hpp"

#include "esp_log.h"
#include "esp_err.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "debug_log.hpp"


// =========================================================
// Configuration
// =========================================================

static constexpr const char *TAG = "TELEMETRY_MANAGER";

namespace
{
    constexpr uint32_t QUEUE_WAIT_MS = 100;

    // Vehicle normally pushes telemetry automatically.
    constexpr uint32_t CONNECTION_TIMEOUT_MS = 5000;

    // Request telemetry only after connection timeout.
    constexpr uint32_t REQUEST_INTERVAL_MS = 2000;

    // Periodic statistics.
    constexpr uint32_t STATS_INTERVAL_MS = 10000;

    constexpr UBaseType_t QUEUE_LENGTH = 10;

    constexpr uint32_t TASK_STACK_SIZE = 6144; // + analytics: float formatting, NVS writes
    constexpr UBaseType_t TASK_PRIORITY = 5;

    TickType_t ticks(uint32_t ms)
    {
        const TickType_t value = pdMS_TO_TICKS(ms);
        return value > 0 ? value : 1;
    }
}

// =========================================================
// Static instance
// =========================================================

TelemetryManager *TelemetryManager::instance_ = nullptr;

// =========================================================
// Constructor / Destructor
// =========================================================

TelemetryManager::TelemetryManager(
    Datalink &datalink,
    DTCManager &dtc_manager
)
    : datalink_(datalink),
      dtc_manager_(dtc_manager)
{
}

TelemetryManager::~TelemetryManager()
{
    stop();
}

// =========================================================
// Initialization
// =========================================================

bool TelemetryManager::init(const uint8_t *peer_mac)
{
    if (initialized_)
    {
        ESP_LOGW(TAG, "Telemetry manager already initialized");
        return false;
    }

    if (peer_mac == nullptr)
    {
        ESP_LOGE(TAG, "Invalid peer MAC");
        return false;
    }

    if (instance_ != nullptr && instance_ != this)
    {
        ESP_LOGE(TAG, "Another TelemetryManager instance is active");
        return false;
    }

    std::memcpy(
        peer_mac_,
        peer_mac,
        ESP_NOW_ETH_ALEN
    );

    connected_.store(false);
    dropped_packets_.store(0);
    total_received_.store(0);
    total_dropped_.store(0);
    total_rejected_.store(0);
    last_packet_us_.store(0);

    telemetry_queue_ = xQueueCreate(
        QUEUE_LENGTH,
        sizeof(TelemetryEvent)
    );

    if (telemetry_queue_ == nullptr)
    {
        ESP_LOGE(TAG, "Failed to create telemetry queue");
        return false;
    }

    data_mutex_ = xSemaphoreCreateMutex();

    if (data_mutex_ == nullptr)
    {
        ESP_LOGE(TAG, "Failed to create telemetry mutex");

        vQueueDelete(telemetry_queue_);
        telemetry_queue_ = nullptr;

        return false;
    }

    latest_data_ = {};
    latest_measurements_ = {};
    measurements_valid_ = false;
    trip_computer_.reset();
    last_trip_sample_us_ = 0;
    last_injector_pulse_ms_ = std::numeric_limits<float>::quiet_NaN();
    last_fuel_lph_ = std::numeric_limits<float>::quiet_NaN();
    last_instant_kml_ = std::numeric_limits<float>::quiet_NaN();

    instance_ = this;

    datalink_.register_telemetry_callback(
        telemetry_callback
    );

    BaseType_t result = xTaskCreate(
        task_entry,
        "telemetry_task",
        TASK_STACK_SIZE,
        this,
        TASK_PRIORITY,
        &task_handle_
    );

    if (result != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create telemetry task");

        // Assumes nullptr unregisters the callback.
        datalink_.register_telemetry_callback(nullptr);

        instance_ = nullptr;

        vQueueDelete(telemetry_queue_);
        telemetry_queue_ = nullptr;

        vSemaphoreDelete(data_mutex_);
        data_mutex_ = nullptr;

        return false;
    }

    initialized_ = true;

    DBG_LOGI(TAG, "Telemetry manager initialized");

    DBG_LOGI(
        TAG,
        "Vehicle peer: %02X:%02X:%02X:%02X:%02X:%02X",
        peer_mac_[0], peer_mac_[1], peer_mac_[2],
        peer_mac_[3], peer_mac_[4], peer_mac_[5]
    );

    return true;
}

// =========================================================
// Shutdown
// =========================================================

void TelemetryManager::stop()
{
    if (!initialized_ &&
        telemetry_queue_ == nullptr &&
        data_mutex_ == nullptr)
    {
        return;
    }

    DBG_LOGI(TAG, "Stopping telemetry manager");

    connected_.store(false);

    // Prevent new callbacks from being registered through
    // the Datalink dispatcher.
    //
    // IMPORTANT: The application must ensure no ESP-NOW
    // receive callback remains in flight before destroying
    // this manager's queue and mutex.
    datalink_.register_telemetry_callback(nullptr);

    if (task_handle_ != nullptr)
    {
        TaskHandle_t task = task_handle_;
        task_handle_ = nullptr;

        if (task != xTaskGetCurrentTaskHandle())
        {
            vTaskDelete(task);
        }
        else
        {
            ESP_LOGW(
                TAG,
                "stop() called from telemetry task"
            );

            // Resource deletion from the same task would
            // require a separate shutdown coordinator.
            return;
        }
    }

    if (instance_ == this)
    {
        instance_ = nullptr;
    }

    if (telemetry_queue_ != nullptr)
    {
        vQueueDelete(telemetry_queue_);
        telemetry_queue_ = nullptr;
    }

    if (data_mutex_ != nullptr)
    {
        vSemaphoreDelete(data_mutex_);
        data_mutex_ = nullptr;
    }

    initialized_ = false;

    DBG_LOGI(TAG, "Telemetry manager stopped");
}

// =========================================================
// FreeRTOS entry point
// =========================================================

void TelemetryManager::task_entry(void *arg)
{
    auto *manager =
        static_cast<TelemetryManager *>(arg);

    if (manager != nullptr)
    {
        manager->task_loop();
    }

    vTaskDelete(nullptr);
}

// =========================================================
// Telemetry task
// =========================================================

void TelemetryManager::task_loop()
{
    DBG_LOGI(TAG, "Telemetry task started");

    TelemetryEvent event{};

    TickType_t last_packet_tick = xTaskGetTickCount();
    TickType_t last_request_tick = last_packet_tick;
    TickType_t last_stats_tick = last_packet_tick;

    const TickType_t connection_timeout =
        ticks(CONNECTION_TIMEOUT_MS);

    const TickType_t request_interval =
        ticks(REQUEST_INTERVAL_MS);

    const TickType_t stats_interval =
        ticks(STATS_INTERVAL_MS);

    uint32_t received_packets = 0;
    uint32_t rejected_packets = 0;

    while (true)
    {
        // -------------------------------------------------
        // Receive queued ESP-NOW telemetry
        // -------------------------------------------------

        if (xQueueReceive(
                telemetry_queue_,
                &event,
                ticks(QUEUE_WAIT_MS)) == pdTRUE)
        {
            // Accept only the configured vehicle.
            if (std::memcmp(
                    event.mac,
                    peer_mac_,
                    ESP_NOW_ETH_ALEN) == 0)
            {
                process_telemetry(event);

                last_packet_tick = xTaskGetTickCount();
                last_packet_us_.store(esp_timer_get_time());

                ++received_packets;
                total_received_.fetch_add(1);
            }
            else
            {
                ++rejected_packets;
                total_rejected_.fetch_add(1);
            }
        }

        const TickType_t now = xTaskGetTickCount();

        // -------------------------------------------------
        // Connection timeout
        // -------------------------------------------------

        if ((now - last_packet_tick) >= connection_timeout)
        {
            // Atomic exchange returns previous state.
            const bool was_connected =
                connected_.exchange(false);

            if (was_connected)
            {
                ESP_LOGW(
                    TAG,
                    "Vehicle telemetry connection lost"
                );
            }

            // ---------------------------------------------
            // Request telemetry when the stream is stale
            // ---------------------------------------------

            if ((now - last_request_tick) >= request_interval)
            {
                const bool queued =
                    datalink_.send_telemetry_request(peer_mac_);

                if (!queued)
                {
                    ESP_LOGW(
                        TAG,
                        "Failed to queue telemetry request"
                    );
                }

                last_request_tick = now;
            }
        }

        // -------------------------------------------------
        // Periodic statistics
        // -------------------------------------------------

        if ((now - last_stats_tick) >= stats_interval)
        {
            const uint32_t dropped =
                dropped_packets_.exchange(0);

            if (dropped > 0 || rejected_packets > 0)
            {
                ESP_LOGW(
                    TAG,
                    "Telemetry statistics: "
                    "received=%lu, dropped=%lu, rejected=%lu",
                    static_cast<unsigned long>(received_packets),
                    static_cast<unsigned long>(dropped),
                    static_cast<unsigned long>(rejected_packets)
                );
            }

            received_packets = 0;
            rejected_packets = 0;

            last_stats_tick = now;
        }
    }
}

// =========================================================
// ESP-NOW receive callback
// =========================================================

void TelemetryManager::telemetry_callback(
    const uint8_t *mac_addr,
    const Datalink::EcuTelemetryData &data
)
{
    TelemetryManager *manager = instance_;

    if (manager == nullptr ||
        manager->telemetry_queue_ == nullptr ||
        mac_addr == nullptr)
    {
        return;
    }

    // Ignore packets from unexpected devices.
    if (std::memcmp(
            mac_addr,
            manager->peer_mac_,
            ESP_NOW_ETH_ALEN) != 0)
    {
        return;
    }

    TelemetryEvent event{};

    std::memcpy(
        event.mac,
        mac_addr,
        ESP_NOW_ETH_ALEN
    );

    // IMPORTANT:
    // Preserve the incoming structure exactly.
    // No offset changes or byte conversions.
    event.data = data;

    // ESP-NOW callback must not block.
    if (xQueueSend(
            manager->telemetry_queue_,
            &event,
            0) != pdTRUE)
    {
        manager->dropped_packets_.fetch_add(1);
        manager->total_dropped_.fetch_add(1);
    }
}

// =========================================================
// Process received telemetry
// =========================================================

void TelemetryManager::process_telemetry(
    const TelemetryEvent &event
)
{
    if (std::memcmp(
            event.mac,
            peer_mac_,
            ESP_NOW_ETH_ALEN) != 0)
    {
        return;
    }

    if (data_mutex_ == nullptr)
    {
        return;
    }

    const bool was_connected = connected_.load();

    // -----------------------------------------------------
    // Update telemetry snapshot
    // -----------------------------------------------------

    if (xSemaphoreTake(
            data_mutex_,
            ticks(10)) != pdTRUE)
    {
        ESP_LOGW(
            TAG,
            "Telemetry snapshot mutex timeout"
        );

        return;
    }

    // Preserve the received transport structure unchanged.
    latest_data_ = event.data;

    //ESP_LOG_BUFFER_HEX(TAG, &event.data, sizeof(event.data));   // 41 bytes, 16 per line

    // Decode the actual ESP-NOW structure (41 named bytes), not a 47-byte
    // raw ALDL frame. The two formats have different sizes.
    EcuMeasurements decoded{};
    const bool decoded_ok = EcuDecoder::decode(event.data, decoded);
    TelemetryFrame frame{}; // handed to observer_ after the mutex is released

    if (decoded_ok)
    {
        latest_measurements_ = decoded;

        // Derive trip data exactly once per accepted, decoded packet;
        // do not integrate in the 100-ms UI refresh task.
        const int64_t now_us = esp_timer_get_time();
        const float pulse_ms = decoded.inject_ms; // byte 12 * 0.122 ms
        const float speed_kmh = static_cast<float>(event.data.speed);
        const float engine_rpm = static_cast<float>(event.data.engine_RPM) * 25.0f;

        const float fuel_lph =
            fuel_calculator_.liters_per_hour(pulse_ms, engine_rpm);

        last_injector_pulse_ms_ = pulse_ms;
        last_fuel_lph_ = fuel_lph;
        last_instant_kml_ =
            FuelCalculator::instantaneous_kml(speed_kmh, fuel_lph);

        if (last_trip_sample_us_ > 0 && now_us > last_trip_sample_us_)
        {
            TripComputer::Sample sample{};
            sample.speed_kmh = speed_kmh;
            sample.engine_rpm = engine_rpm;
            sample.fuel_lph = fuel_lph; // NaN unless properly calibrated
            sample.delta_seconds =
                static_cast<double>(now_us - last_trip_sample_us_) / 1000000.0;
            trip_computer_.update(sample);
        }
        last_trip_sample_us_ = now_us;

        frame.time_us = now_us;
        frame.raw = event.data;
        frame.m = decoded;
        frame.fuel_lph = fuel_lph;
    }
    else
    {
        // Break the integration timeline after an invalid ALDL frame.
        last_trip_sample_us_ = 0;
        last_injector_pulse_ms_ = std::numeric_limits<float>::quiet_NaN();
        last_fuel_lph_ = std::numeric_limits<float>::quiet_NaN();
        last_instant_kml_ = std::numeric_limits<float>::quiet_NaN();
    }
    measurements_valid_ = decoded_ok;

    // Rate-limit diagnostics so incoming ESP-NOW data does not spam logs.
    static uint32_t decode_failures = 0;
    static bool first_decode_logged = false;
    if (!decoded_ok && (++decode_failures % 20U) == 0U)
    {
        ESP_LOGE(TAG,
                 "Telemetry rejected: header=%02X %02X",
                 static_cast<unsigned>(event.data.block_size),
                 static_cast<unsigned>(event.data.data_type));
    }
    else if (decoded_ok && !first_decode_logged)
    {
        //ESP_LOGI(TAG, "41-byte telemetry decoded successfully");
        first_decode_logged = true;
    }

    connected_.store(true);

    xSemaphoreGive(data_mutex_);

    if (decoded_ok && observer_ != nullptr)
        observer_->on_frame(frame);

    if (!was_connected)
    {
        DBG_LOGI(
            TAG,
            "Vehicle telemetry connected"
        );
    }

    // Diagnostic trouble-code processing remains disabled until the
    // Multec ALDL DTC offsets are verified. Do not scan arbitrary frame bytes.

}

// =========================================================
// Get latest telemetry
// =========================================================

bool TelemetryManager::get_snapshot(
    Datalink::EcuTelemetryData &data
)
{
    if (data_mutex_ == nullptr)
    {
        return false;
    }

    if (xSemaphoreTake(
            data_mutex_,
            ticks(10)) != pdTRUE)
    {
        return false;
    }

    const bool valid = connected_.load();

    if (valid)
    {
        data = latest_data_;
    }

    xSemaphoreGive(data_mutex_);

    return valid;
}

// =========================================================
// Connection status
// =========================================================

bool TelemetryManager::is_connected() const
{
    return connected_.load();
}

bool TelemetryManager::get_link_stats(LinkStats &out) const
{
    out = LinkStats { };
    if (!initialized_)
        return false;

    out.connected = connected_.load();
    out.received_packets = total_received_.load();
    out.dropped_packets = total_dropped_.load();
    out.rejected_packets = total_rejected_.load();

    const int64_t last = last_packet_us_.load();
    if (last > 0)
    {
        const int64_t age_ms = (esp_timer_get_time() - last) / 1000;
        out.last_packet_age_ms = age_ms >= static_cast<int64_t>(UINT32_MAX - 1)
            ? UINT32_MAX - 1 : static_cast<uint32_t>(age_ms < 0 ? 0 : age_ms);
    }

    std::memcpy(out.vehicle_mac, peer_mac_, ESP_NOW_ETH_ALEN);
    out.vehicle_peer_registered = esp_now_is_peer_exist(peer_mac_);
    out.dashboard_mac_valid = esp_wifi_get_mac(WIFI_IF_STA, out.dashboard_mac) == ESP_OK;
    return true;
}

// =========================================================
// DTC clear request
// =========================================================

bool TelemetryManager::request_dtc_clear()
{
    if (!initialized_)
    {
        ESP_LOGW(TAG, "DTC clear ignored: telemetry not initialized");
        return false;
    }

    const bool queued = datalink_.send_dtc_clear_request(peer_mac_);

    if (queued)
        DBG_LOGI(TAG, "DTC clear request sent to vehicle");
    else
        ESP_LOGW(TAG, "Failed to queue DTC clear request");

    return queued;
}

// =========================================================
// Get decoded sensor snapshot (not raw structure)
// =========================================================

bool TelemetryManager::get_measurements(EcuMeasurements &out)
{
    if (data_mutex_ == nullptr) return false;
    if (xSemaphoreTake(data_mutex_, ticks(10)) != pdTRUE) return false;

    const bool valid = connected_.load() && measurements_valid_;
    if (valid) out = latest_measurements_;

    xSemaphoreGive(data_mutex_);
    return valid;
}

// =========================================================
// Read-only trip snapshots for UI (caller gets a safe copy)
// =========================================================

bool TelemetryManager::get_trip_statistics(TripComputer::Statistics &out)
{
    if (data_mutex_ == nullptr ||
        xSemaphoreTake(data_mutex_, ticks(20)) != pdTRUE)
        return false;

    out = trip_computer_.snapshot();
    xSemaphoreGive(data_mutex_);
    return true;
}

bool TelemetryManager::get_fuel_trip_snapshot(FuelTripSnapshot &out)
{
    if (data_mutex_ == nullptr ||
        xSemaphoreTake(data_mutex_, ticks(20)) != pdTRUE)
        return false;

    out.trip = trip_computer_.snapshot();
    out.calibrated = fuel_calculator_.is_calibrated();
    out.telemetry_fresh = connected_.load() && measurements_valid_;

    // Historical statistics remain accessible after link loss;
    // live values do not pretend to be current.
    if (out.telemetry_fresh)
    {
        out.injector_pulse_ms = last_injector_pulse_ms_;
        out.fuel_lph = last_fuel_lph_;
        out.instant_kml = last_instant_kml_;
    }
    else
    {
        out.injector_pulse_ms = std::numeric_limits<float>::quiet_NaN();
        out.fuel_lph = std::numeric_limits<float>::quiet_NaN();
        out.instant_kml = std::numeric_limits<float>::quiet_NaN();
    }

    xSemaphoreGive(data_mutex_);
    return true;
}

bool TelemetryManager::configure_fuel(const FuelCalculator::Config &config)
{
    if (data_mutex_ == nullptr)
    {
        if (!fuel_calculator_.configure(config)) return false;
        trip_computer_.reset();
        last_trip_sample_us_ = 0;
        return true;
    }

    if (xSemaphoreTake(data_mutex_, ticks(100)) != pdTRUE) return false;
    const bool ok = fuel_calculator_.configure(config);
    if (ok)
    {
        trip_computer_.reset();
        last_trip_sample_us_ = 0;
        last_fuel_lph_ = std::numeric_limits<float>::quiet_NaN();
        last_instant_kml_ = std::numeric_limits<float>::quiet_NaN();
    }
    xSemaphoreGive(data_mutex_);
    return ok;
}

void TelemetryManager::reset_trip()
{
    if (data_mutex_ == nullptr) return;
    if (xSemaphoreTake(data_mutex_, ticks(100)) != pdTRUE) return;
    trip_computer_.reset();
    last_trip_sample_us_ = 0;
    xSemaphoreGive(data_mutex_);
}
