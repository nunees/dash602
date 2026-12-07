#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>

// Estimated tank level, refuel log and automatic consumption calibration,
// persisted in NVS (namespace "corsair_fl").
//
// Level: set by a refuel, then lowered by the injector-based fuel flow of
// every telemetry frame. There is no tank-level sensor.
//
// Calibration (full-to-full): between two full fills the pump measured
// `added` litres while the injectors, at calibration 1.0, estimated `raw`
// litres. added / raw is the absolute calibration factor. Raw litres are
// kept uncalibrated so a factor change mid-tank does not skew the result.
//
// on_frame()/on_link_lost() run on the telemetry tasks; the rest on the
// LVGL task. One mutex guards the state; flash writes happen outside it.
class FuelTank final
{
public:
    static constexpr std::size_t HISTORY = 10;
    static constexpr float SAVE_EVERY_L = 0.5f;
    static constexpr double MAX_FRAME_GAP_S = 2.0;
    // Less fuel than this between full fills is too noisy to calibrate.
    static constexpr float MIN_CALIBRATION_L = 10.0f;
    static constexpr float MIN_KML_DISTANCE_KM = 50.0f;
    static constexpr float MAX_REFUEL_L = 200.0f;

    struct Record
    {
        uint32_t odometer_km = 0;
        float liters = 0.0f;
        bool full = false;
        float real_kml = std::numeric_limits<float>::quiet_NaN(); // full-to-full only
    };

    struct Snapshot
    {
        bool level_known = false;
        float level_l = 0.0f;
        bool has_full_baseline = false;    // a previous full fill exists
        float last_real_kml = std::numeric_limits<float>::quiet_NaN();
        float calibration = 1.0f;
        uint8_t history_count = 0;
        Record last { };                   // most recent refuel, if any
    };

    enum class Calibration : uint8_t
    {
        PARTIAL,        // partial fill: added to the next full-to-full window
        BASELINE,       // first full fill: reference for the next one
        APPLIED,        // new factor computed (new_calibration)
        TOO_LITTLE,     // window under MIN_CALIBRATION_L
        OUT_OF_RANGE,   // computed factor outside the Settings limits
    };

    struct RefuelOutcome
    {
        bool saved = false;
        bool level_known = false;
        float level_l = 0.0f;
        Calibration calibration = Calibration::PARTIAL;
        float new_calibration = std::numeric_limits<float>::quiet_NaN();
        float measured_l = 0.0f;   // pumped over the full-to-full window
        float distance_km = 0.0f;  // driven over the window
        float real_kml = std::numeric_limits<float>::quiet_NaN();
    };

    void load();
    // The factor TelemetryManager currently applies to fuel flow.
    void set_calibration(float calibration);

    // ---- Telemetry side ----
    // fuel_lph: calibrated flow of this frame (NaN = unavailable).
    void on_frame(int64_t time_us, float fuel_lph);
    void on_link_lost();

    // ---- UI side ----
    Snapshot snapshot() const;
    RefuelOutcome record_refuel(float liters, bool full, float tank_capacity_l, uint32_t odometer_km);
    std::size_t history(std::array<Record, HISTORY> &out) const;

private:
    struct State
    {
        bool level_known = false;
        float level_l = 0.0f;
        bool has_full_baseline = false;
        float raw_since_full_l = 0.0f;     // injector estimate at calibration 1.0
        float added_since_full_l = 0.0f;   // partial fills since the last full one
        uint32_t last_full_odometer_km = 0;
        float last_real_kml = std::numeric_limits<float>::quiet_NaN();
        uint16_t auto_calibrations = 0;
    };

    bool persist_state();
    bool persist_history();

    std::mutex flash_lock_; // taken before lock_, never inside it
    mutable std::mutex lock_;
    State state_ { };
    std::array<Record, HISTORY> history_ { }; // newest first
    std::size_t history_count_ = 0;
    float calibration_ = 1.0f;
    float unsaved_l_ = 0.0f;
    int64_t last_frame_us_ = 0;
};
