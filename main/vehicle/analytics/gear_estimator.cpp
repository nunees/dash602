#include "gear_estimator.hpp"

#include <algorithm>
#include <cmath>

GearEstimator::GearEstimator(const Config &config) : config_(config)
{
    nominal_k_ = config_.tire_circumference_m * 60.0f / 1000.0f / config_.final_drive;
    k_ = nominal_k_;
}

uint8_t GearEstimator::nearest(float speed_kmh, float rpm, float &error) const
{
    error = 1.0f;
    if (!std::isfinite(speed_kmh) || !std::isfinite(rpm) || rpm <= 0.0f || speed_kmh <= 0.0f)
        return 0;
    const float measured = speed_kmh / rpm;
    uint8_t best = 0;
    for (std::size_t i = 0; i < GEARS; ++i)
    {
        const float expected = k_ / config_.ratios[i];
        const float e = std::fabs(measured / expected - 1.0f);
        if (e < error)
        {
            error = e;
            best = static_cast<uint8_t>(i + 1);
        }
    }
    return best;
}

uint8_t GearEstimator::update(float speed_kmh, float rpm, float dt_s)
{
    float error = 1.0f;
    const bool moving = std::isfinite(speed_kmh) && std::isfinite(rpm) &&
                        speed_kmh >= MIN_SPEED_KMH && rpm >= MIN_RPM;
    const uint8_t closest = moving ? nearest(speed_kmh, rpm, error) : 0;
    const uint8_t candidate = closest != 0 && error <= MATCH_TOL ? closest : 0;

    // ---- Shown gear: needs CONFIRM_SAMPLES in a row (no flicker mid-shift).
    if (candidate == candidate_)
        candidate_count_ = static_cast<uint8_t>(std::min<int>(candidate_count_ + 1, 255));
    else
    {
        candidate_ = candidate;
        candidate_count_ = 1;
    }
    if (candidate_count_ >= CONFIRM_SAMPLES)
        shown_ = candidate_;

    // ---- Learn k while cruising steadily in one gear --------------------------
    const bool learnable = closest != 0 && error <= LEARN_TOL && speed_kmh >= LEARN_MIN_SPEED_KMH &&
                           rpm >= LEARN_MIN_RPM && std::isfinite(dt_s) && dt_s > 0.0f && dt_s < 2.0f;
    if (learnable && closest == steady_gear_)
        steady_s_ += dt_s;
    else
    {
        steady_gear_ = learnable ? closest : 0;
        steady_s_ = 0.0f;
    }
    if (learnable && steady_s_ >= LEARN_STEADY_S)
    {
        const float observed = speed_kmh / rpm * config_.ratios[closest - 1];
        k_ += (observed - k_) * std::min(1.0f, dt_s / 20.0f); // ~20 s time constant
        k_ = std::clamp(k_, nominal_k_ * (1.0f - MAX_CORRECTION), nominal_k_ * (1.0f + MAX_CORRECTION));
    }
    return shown_;
}
