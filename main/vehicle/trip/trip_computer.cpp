#include "trip_computer.hpp"

#include <cmath>
#include <limits>

namespace
{
constexpr double SECONDS_PER_HOUR = 3600.0;
constexpr double MINIMUM_FUEL_L = 0.000001;

bool within_range(float value, float maximum)
{
    return std::isfinite(value) && value >= 0.0f && value <= maximum;
}
} // namespace

TripComputer::TripComputer() = default;

TripComputer::TripComputer(const Config &config) : config_(config) {}

void TripComputer::update(float speed_kmh, float fuel_lph, double delta_seconds)
{
    Sample sample;
    sample.speed_kmh = speed_kmh;
    sample.fuel_lph = fuel_lph;
    sample.delta_seconds = delta_seconds;
    update(sample);
}

void TripComputer::update(const Sample &sample)
{
    const double dt = sample.delta_seconds;

    // Nunca extrapolar distancia/combustivel por pausas longas de telemetria.
    if (!std::isfinite(dt) || dt <= 0.0 || dt > config_.max_interval_seconds)
    {
        ++ignored_samples_;
        return;
    }

    ++accepted_samples_;
    elapsed_seconds_ += dt;

    const bool speed_valid = within_range(sample.speed_kmh, config_.max_speed_kmh);
    const bool fuel_valid = within_range(sample.fuel_lph, config_.max_fuel_lph);
    const bool rpm_valid = within_range(sample.engine_rpm, config_.max_rpm);

    if (speed_valid)
    {
        const double distance = static_cast<double>(sample.speed_kmh) * dt / SECONDS_PER_HOUR;
        distance_km_ += distance;
        speed_valid_seconds_ += dt;

        if (sample.speed_kmh > config_.moving_speed_threshold_kmh)
            moving_seconds_ += dt;

        // Integrar distancia e combustivel do MESMO intervalo evita
        // medias distorcidas quando algum sensor esta indisponivel.
        if (fuel_valid)
        {
            covered_distance_km_ += distance;
            fuel_used_l_ += static_cast<double>(sample.fuel_lph) * dt / SECONDS_PER_HOUR;
            fuel_valid_seconds_ += dt;
        }
    }

    if (rpm_valid)
    {
        rpm_valid_seconds_ += dt;
        if (sample.engine_rpm > 0.0f)
            engine_running_seconds_ += dt;
    }
}

TripComputer::Statistics TripComputer::snapshot() const
{
    Statistics result;
    result.distance_km = distance_km_;
    result.fuel_used_l = fuel_used_l_;
    result.elapsed_seconds = elapsed_seconds_;
    result.moving_seconds = moving_seconds_;
    result.engine_running_seconds = engine_running_seconds_;
    result.accepted_samples = accepted_samples_;
    result.ignored_samples = ignored_samples_;

    result.speed_coverage_percent = percentage(speed_valid_seconds_, elapsed_seconds_);
    result.fuel_coverage_percent = percentage(fuel_valid_seconds_, elapsed_seconds_);
    result.rpm_coverage_percent = percentage(rpm_valid_seconds_, elapsed_seconds_);

    // Sem cobertura confiavel de velocidade, nao divulgar velocidade media.
    if (elapsed_seconds_ > 0.0 &&
        speed_valid_seconds_ / elapsed_seconds_ >= config_.minimum_fuel_coverage)
    {
        result.average_speed_kmh = distance_km_ * SECONDS_PER_HOUR / elapsed_seconds_;
        if (moving_seconds_ > 0.0)
            result.moving_average_speed_kmh = distance_km_ * SECONDS_PER_HOUR / moving_seconds_;
    }

    // So divulgar consumo medio com uma cobertura minima de telemetria
    // e distancia suficiente. A taxa de combustivel precisa ser calibrada
    // antes de entrar como fuel_lph (NaN quando nao estiver calibrada).
    if (elapsed_seconds_ > 0.0 &&
        fuel_valid_seconds_ / elapsed_seconds_ >= config_.minimum_fuel_coverage &&
        covered_distance_km_ >= config_.minimum_distance_km &&
        fuel_used_l_ > MINIMUM_FUEL_L)
    {
        result.average_consumption_kml = covered_distance_km_ / fuel_used_l_;
        result.average_consumption_l_per_100km =
            100.0 * fuel_used_l_ / covered_distance_km_;
    }

    return result;
}

float TripComputer::average_kml() const
{
    return static_cast<float>(snapshot().average_consumption_kml);
}

float TripComputer::average_l_per_100km() const
{
    return static_cast<float>(snapshot().average_consumption_l_per_100km);
}

void TripComputer::reset()
{
    distance_km_ = 0.0;
    covered_distance_km_ = 0.0;
    fuel_used_l_ = 0.0;
    elapsed_seconds_ = 0.0;
    moving_seconds_ = 0.0;
    engine_running_seconds_ = 0.0;
    speed_valid_seconds_ = 0.0;
    fuel_valid_seconds_ = 0.0;
    rpm_valid_seconds_ = 0.0;
    accepted_samples_ = 0;
    ignored_samples_ = 0;
}

double TripComputer::unavailable()
{
    return std::numeric_limits<double>::quiet_NaN();
}

double TripComputer::percentage(double valid, double total)
{
    if (total <= 0.0)
        return 0.0;
    return 100.0 * valid / total;
}
