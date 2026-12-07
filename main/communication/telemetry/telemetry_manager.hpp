#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

#include "esp_now.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "datalink.hpp"
#include "ecu_decoder.hpp"
#include "trip_computer.hpp"
#include "fuel_calculator.hpp"
#include "fuel_trip_snapshot.hpp"
#include "telemetry_frame.hpp"

// Forward declaration: the manager holds a reference, not an owned instance.
class DTCManager;

class TelemetryManager
{
public:
    TelemetryManager(Datalink &datalink, DTCManager &dtc_manager);
    ~TelemetryManager();

    TelemetryManager(const TelemetryManager &) = delete;
    TelemetryManager &operator=(const TelemetryManager &) = delete;

    bool init(const uint8_t *peer_mac);
    void stop();

    // Original ESP-NOW payload; no data conversion or byte shifting.
    bool get_snapshot(Datalink::EcuTelemetryData &data);

    // Decoded measurements from the 41-byte ESP-NOW telemetry structure.
    bool get_measurements(EcuMeasurements &out);

    bool is_connected() const;

    // Lifetime link counters for the Connections screen (lock-free).
    struct LinkStats
    {
        bool connected = false;            // valid packets within the timeout
        uint32_t received_packets = 0;     // from the configured vehicle
        uint32_t dropped_packets = 0;      // queue full in the ESP-NOW callback
        uint32_t rejected_packets = 0;     // from any other MAC
        uint32_t last_packet_age_ms = UINT32_MAX; // UINT32_MAX = never
        uint8_t vehicle_mac[ESP_NOW_ETH_ALEN] { };
        uint8_t dashboard_mac[ESP_NOW_ETH_ALEN] { };
        bool vehicle_peer_registered = false;
        bool dashboard_mac_valid = false;
    };
    bool get_link_stats(LinkStats &out) const;

    // Asks the vehicle bridge to erase the ECU trouble codes (KW81 02 05 F9).
    // true only means the ESP-NOW packet was queued, not that the ECU cleared.
    bool request_dtc_clear();

    // Trip stats are accumulated ONLY as new validated ESP-NOW packets arrive.
    bool get_trip_statistics(TripComputer::Statistics &out);
    bool get_fuel_trip_snapshot(FuelTripSnapshot &out);

    // Calibrate only with injector flow AND confirmed injection event frequency.
    // Changing calibration resets the current trip to avoid mixing estimates.
    bool configure_fuel(const FuelCalculator::Config &config);
    void reset_trip();

    // Receives every decoded frame on the telemetry task (datalogger,
    // alarms, timers, mixture map). Set before init(); not owned.
    void set_frame_observer(FrameObserver *observer) { observer_ = observer; }

private:
    struct TelemetryEvent
    {
        uint8_t mac[ESP_NOW_ETH_ALEN] { };
        Datalink::EcuTelemetryData data { };
    };

    static void task_entry(void *arg);
    void task_loop();

    static void telemetry_callback(const uint8_t *mac_addr, const Datalink::EcuTelemetryData &data);

    void process_telemetry(const TelemetryEvent &event);

    static TelemetryManager *instance_;

    Datalink &datalink_;
    DTCManager &dtc_manager_;

    uint8_t peer_mac_[ESP_NOW_ETH_ALEN] { };

    QueueHandle_t telemetry_queue_ = nullptr;
    SemaphoreHandle_t data_mutex_ = nullptr;
    TaskHandle_t task_handle_ = nullptr;

    Datalink::EcuTelemetryData latest_data_ { };
    EcuMeasurements latest_measurements_ { };
    bool measurements_valid_ = false; // Protected by data_mutex_.

    TripComputer trip_computer_ { };
    FuelCalculator fuel_calculator_ { FuelCalculator::Config {
        0.0f, // Injector flow (cc/min)
        0.0f, // Injection events per revolution
        4     // Number of injectors
    } };
    int64_t last_trip_sample_us_ = 0;
    float last_injector_pulse_ms_ = std::numeric_limits<float>::quiet_NaN();
    float last_fuel_lph_ = std::numeric_limits<float>::quiet_NaN();
    float last_instant_kml_ = std::numeric_limits<float>::quiet_NaN();

    std::atomic<bool> connected_ { false };
    std::atomic<uint32_t> dropped_packets_ { 0 };   // reset every stats log
    std::atomic<uint32_t> total_received_ { 0 };
    std::atomic<uint32_t> total_dropped_ { 0 };
    std::atomic<uint32_t> total_rejected_ { 0 };
    std::atomic<int64_t> last_packet_us_ { 0 };      // 0 = never

    bool initialized_ = false;
    FrameObserver *observer_ = nullptr;
};
