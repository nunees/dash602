#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "telemetry_frame.hpp"

// Manual datalogger (INICIAR / PARAR on the Datalogger page).
//
// Recording never touches the SD card: the SD shares SPI3 with the
// touchscreen, and switching the bus mid-drive would take touch away.
// Instead, while recording:
//   telemetry task -> lock-free ring (38-byte entries) -> logger task ->
//   /flash/RECnnnnn.BIN on the internal "storage" partition (~75 min).
// On PARAR (or EXPORTAR) the logger switches the bus to the SD card ONCE and
// converts every pending recording to CSV (MegaLogViewer / Excel):
//   /sdcard/LOGS/LOGnnnnn.CSV   samples
//   /sdcard/LOGS/SESSIONS.CSV   one summary line per recording
//   /sdcard/LOGS/EVENTS.CSV     alarms, timer results and markers
// then deletes the flash copy. Without a card, recordings stay in flash
// until an export succeeds.
//
// RAW option (for mapping unknown bytes, see ecu/decoder/bytes.md): each
// frame also stores the bytes the decoder does not use (0..11, 41..46) as a
// second entry, and the export adds RAWnnnnn.CSV with all 47 bytes in hex.
class DataLogger
{
public:
    enum class State : uint8_t { STARTING, IDLE, RECORDING, EXPORTING };
    enum class Result : uint8_t { NONE, EXPORTED, NO_SD, FLASH_FULL, FLASH_ERROR, WRITE_ERROR };

    // Switches SPI3 to the SD card (mounted at /sdcard) and back to touch.
    struct SdAccess
    {
        esp_err_t (*acquire)(void *ctx) = nullptr;
        esp_err_t (*release)(void *ctx) = nullptr;
        void *ctx = nullptr;
    };

    struct SessionRecord
    {
        uint32_t number = 0;
        uint32_t duration_s = 0;
        float distance_km = 0.0f;
    };
    static constexpr std::size_t MAX_RECORDS = 12;

    struct Status
    {
        State state = State::STARTING;
        bool recording = false;
        uint32_t session = 0;          // current / last recording number
        uint32_t total_sessions = 0;   // recordings ever started
        bool raw_enabled = false;      // RAW option (applies from the next recording)
        bool raw_recording = false;    // the current recording includes raw packets
        uint32_t elapsed_s = 0;        // current recording
        uint32_t samples = 0;          // current recording
        uint32_t dropped = 0;          // entries lost to a full buffer
        bool flash_ok = false;
        uint8_t flash_used_percent = 0;
        uint32_t pending = 0;          // recordings waiting for SD export
        uint8_t export_percent = 0;
        Result last_result = Result::NONE;
        uint32_t last_exported = 0;    // newest session number exported
        std::array<SessionRecord, MAX_RECORDS> recent { }; // newest first
        std::size_t recent_count = 0;
        uint32_t recent_version = 0;   // changes when `recent` changes
    };

    esp_err_t start(SdAccess sd, bool sd_present);

    // ---- UI commands (any task; carried out by the logger task) ----
    void request_start() { start_request_.store(true); }
    void request_stop() { stop_request_.store(true); }
    void request_export() { export_request_.store(true); }
    // Saved in NVS; takes effect when the next recording starts.
    void request_raw(bool enabled) { raw_request_.store(enabled ? 1 : 0); }

    // ---- Producer (telemetry task only) ----
    void push(const TelemetryFrame &frame, uint8_t alarms, bool marker);
    // Up to 28 characters, stored in order with the samples.
    void log_event(int64_t time_us, const char *text);

    Status status() const;
    bool recording() const { return recording_.load(); }

private:
    struct __attribute__((packed)) Entry
    {
        uint8_t kind;      // Kind
        uint8_t alarms;
        uint8_t marker;
        uint32_t t_ms;     // since recording start
        uint16_t fuel_clph;// 0.01 L/h, 0xFFFF = n/a
        uint8_t body[29];  // DATA: frame bytes 12..40; EVENT: NUL-terminated text;
                           // RAW_REST: bytes 0..11 then 41..46 of the DATA entry before it
    };
    enum Kind : uint8_t { DATA = 0, EVENT = 1, RAW_REST = 2 };
    static constexpr std::size_t REST_HEAD = 12; // bytes 0..11
    static constexpr std::size_t TAIL_OFFSET = 41;
    static constexpr std::size_t REST_TAIL = 6;  // bytes 41..46
    static constexpr std::size_t CAPACITY = 256;  // ~25 s at 10 Hz, 9.7 KB
    static constexpr std::size_t BODY_OFFSET = 12;
    static constexpr std::size_t CHUNK = 32;      // entries per file read/write

    struct Summary
    {
        uint32_t last_t_ms = 0;
        uint32_t samples = 0;
        double distance_km = 0.0;
        uint16_t max_rpm = 0;
        uint16_t max_speed = 0;
        float max_coolant = -100.0f;
        float min_battery = 100.0f;
        uint8_t alarms = 0;
        uint32_t markers = 0;
    };

    static void task_entry(void *arg);
    void run();
    bool push_entry(const Entry &entry);

    bool mount_flash();
    void refresh_flash_usage();
    void begin_recording();
    void drain();
    void end_recording(Result reason);
    void export_all();
    bool export_one(const char *bin_path, uint32_t number, std::size_t &done_bytes, std::size_t total_bytes);
    void write_csv_line(FILE *file, const Entry &e, Summary &s);
    uint32_t count_pending();
    void set_result(Result result);
    void load_records();
    void apply_raw_request();
    void save_records();

    SdAccess sd_ { };
    bool sd_present_ = false;
    TaskHandle_t task_ = nullptr;

    Entry *ring_ = nullptr;
    std::atomic<uint32_t> head_ { 0 }; // producer
    std::atomic<uint32_t> tail_ { 0 }; // consumer
    std::atomic<bool> recording_ { false };
    std::atomic<int64_t> start_us_ { 0 };
    std::atomic<uint32_t> dropped_ { 0 };
    std::atomic<bool> start_request_ { false };
    std::atomic<bool> stop_request_ { false };
    std::atomic<bool> export_request_ { false };
    std::atomic<int8_t> raw_request_ { -1 };   // -1 none, 0 off, 1 on
    std::atomic<bool> raw_setting_ { false };
    std::atomic<bool> raw_active_ { false };   // latched at recording start

    mutable std::mutex status_lock_;
    Status status_ { };

    // Logger-task state.
    bool flash_mounted_ = false;
    FILE *rec_file_ = nullptr;
    uint32_t rec_number_ = 0;
    uint32_t rec_samples_ = 0;
    Entry chunk_[CHUNK] { };
    char line_[256] { };
};
