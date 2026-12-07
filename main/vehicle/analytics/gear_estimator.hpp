#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Engaged gear from speed / rpm: in gear N the car moves
//     speed / rpm = k / ratio[N],   k = tire circumference x 60 / 1000 / final drive
// (km/h per rpm at a 1:1 gear). The closest gear within MATCH_TOL wins;
// otherwise the clutch is in, the car is coasting or shifting (gear 0).
//
// k starts from the spec-sheet values and is refined while cruising steadily
// in a recognised gear, so a different tyre size, final drive or speed
// sensor scale is absorbed (limited to +/- MAX_CORRECTION).
// Pure logic, not thread-safe: one caller (the UI refresh) owns it.
class GearEstimator
{
public:
    static constexpr std::size_t GEARS = 5;

    struct Config
    {
        // Chevrolet F15-5 CR gearbox.
        std::array<float, GEARS> ratios { 3.73f, 2.13f, 1.41f, 1.12f, 0.89f };
        float final_drive = 3.74f;
        // 165/70 R13 or 145/80 R13: both ~562 mm diameter.
        float tire_circumference_m = 1.763f;
    };

    static constexpr float MATCH_TOL = 0.07f;       // shown when within 7 %
    static constexpr float LEARN_TOL = 0.12f;       // learn when within 12 % (half a gear gap)
    static constexpr float MAX_CORRECTION = 0.20f;  // learned k stays within +/- 20 %
    static constexpr float MIN_SPEED_KMH = 5.0f;
    static constexpr float MIN_RPM = 900.0f;
    static constexpr float LEARN_MIN_SPEED_KMH = 20.0f;
    static constexpr float LEARN_MIN_RPM = 1500.0f;
    static constexpr float LEARN_STEADY_S = 3.0f;   // same gear this long before learning
    static constexpr uint8_t CONFIRM_SAMPLES = 2;   // to change the shown gear

    GearEstimator() : GearEstimator(Config { }) {}
    explicit GearEstimator(const Config &config);

    // Returns the gear to show: 1..GEARS, or 0 when unknown.
    uint8_t update(float speed_kmh, float rpm, float dt_s);
    uint8_t gear() const { return shown_; }
    // Learned k / spec-sheet k (1.0 = the spec sheet was right).
    float correction() const { return k_ / nominal_k_; }

    // Closest gear for a speed/rpm pair and its relative error (no state).
    uint8_t nearest(float speed_kmh, float rpm, float &error) const;

private:
    Config config_;
    float nominal_k_ = 0.0f;
    float k_ = 0.0f;
    uint8_t shown_ = 0;
    uint8_t candidate_ = 0;
    uint8_t candidate_count_ = 0;
    uint8_t steady_gear_ = 0;
    float steady_s_ = 0.0f;
};
