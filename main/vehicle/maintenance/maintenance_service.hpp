#pragma once

#include <array>
#include <cstdint>
#include <mutex>

#include "esp_err.h"
#include "maintenance_plan.hpp"

// Owns the maintenance schedule and the device odometer, both kept in NVS
// (namespace "corsair_mt").
//
// The ECU has no odometer: distance is integrated from the speed of each
// telemetry frame, on top of the reading the user enters once. It is
// written to flash every SAVE_EVERY_KM and when the link drops (key off).
//
// on_frame()/on_link_lost() run on the telemetry tasks; everything else on
// the LVGL task. One mutex serializes them; flash writes happen outside it.
class MaintenanceService final
{
public:
    static constexpr double SAVE_EVERY_KM = 1.0;
    // Gaps longer than this are not integrated (link loss, task stall).
    static constexpr double MAX_FRAME_GAP_S = 2.0;
    static constexpr uint16_t MAX_SPEED_KMH = 250;

    struct Snapshot
    {
        uint32_t odometer_km = 0;
        bool odometer_set = false;      // the user entered a reading at least once
        Maintenance::Items items { };
        uint32_t version = 0;           // bumps on every schedule change
        uint8_t pending_mask = 0;       // slots due/overdue and not yet acknowledged
    };

    void load();

    // ---- Telemetry side ----
    void on_frame(int64_t time_us, uint16_t speed_kmh);
    void on_link_lost();

    // ---- UI side ----
    Snapshot snapshot();
    uint32_t odometer_km() const;
    bool set_odometer(uint32_t km);
    // Writes `item` into `slot`; returns false on an invalid slot or a flash error.
    bool save_item(std::size_t slot, const Maintenance::Item &item);
    bool remove_item(std::size_t slot);
    // First free slot, or MAX_ITEMS when the schedule is full.
    std::size_t free_slot();
    // Hides the notice until an item gets worse (soon -> overdue) or reboot.
    void acknowledge();

private:
    // Both copy the current state under lock_ while holding flash_lock_, so
    // writes from different tasks can never land out of order.
    bool persist_items();
    bool persist_odometer(bool user_set);
    void evaluate_locked(std::array<Maintenance::State, Maintenance::MAX_ITEMS> &states) const;

    std::mutex flash_lock_; // taken before lock_, never inside it
    mutable std::mutex lock_;
    Maintenance::Items items_ { };
    double odometer_km_ = 0.0;
    double saved_odometer_km_ = 0.0;
    bool odometer_set_ = false;
    int64_t last_frame_us_ = 0;
    uint32_t version_ = 0;
    std::array<Maintenance::State, Maintenance::MAX_ITEMS> acknowledged_ { };
};
