#pragma once

#include <cstdint>
#include <limits>

// Acumulador de viagem independente de ESP-IDF e LVGL.
// Nao e thread-safe: atualize e consulte pela mesma task, ou proteja com mutex.
class TripComputer
{
public:
    struct Config
    {
        float moving_speed_threshold_kmh = 1.0f;
        float max_speed_kmh = 250.0f;
        float max_fuel_lph = 100.0f;
        float max_rpm = 12000.0f;
        double max_interval_seconds = 2.0;

        // Se a telemetria de combustivel estiver ausente em muitos intervalos,
        // nao apresentar consumo medio potencialmente enganoso.
        double minimum_fuel_coverage = 0.95; // fracao: 0.95 = 95%
        double minimum_distance_km = 0.10;
    };

    struct Sample
    {
        float speed_kmh = std::numeric_limits<float>::quiet_NaN();
        float fuel_lph = std::numeric_limits<float>::quiet_NaN();
        float engine_rpm = std::numeric_limits<float>::quiet_NaN();
        double delta_seconds = 0.0;
    };

    struct Statistics
    {
        double distance_km = 0.0;
        double fuel_used_l = 0.0;           // Apenas intervalos com velocidade + combustivel validos
        double elapsed_seconds = 0.0;
        double moving_seconds = 0.0;
        double engine_running_seconds = 0.0;

        double average_speed_kmh = std::numeric_limits<double>::quiet_NaN();
        double moving_average_speed_kmh = std::numeric_limits<double>::quiet_NaN();
        double average_consumption_kml = std::numeric_limits<double>::quiet_NaN();
        double average_consumption_l_per_100km = std::numeric_limits<double>::quiet_NaN();

        // Cobertura de dados validos (0-100%) sobre o tempo efetivamente processado.
        double speed_coverage_percent = 0.0;
        double fuel_coverage_percent = 0.0;
        double rpm_coverage_percent = 0.0;

        uint32_t accepted_samples = 0;
        uint32_t ignored_samples = 0;
    };

    TripComputer();
    explicit TripComputer(const Config &config);

    // API simples, compativel com o exemplo anterior.
    // Sem RPM: o tempo de motor ligado permanecera indisponivel.
    void update(float speed_kmh, float fuel_lph, double delta_seconds);

    // API completa. Use NaN para qualquer dado indisponivel/nao calibrado.
    void update(const Sample &sample);

    Statistics snapshot() const;
    float average_kml() const;
    float average_l_per_100km() const;
    void reset();

private:
    Config config_{};

    double distance_km_ = 0.0;
    double covered_distance_km_ = 0.0; // Distancia nas amostras com consumo valido
    double fuel_used_l_ = 0.0;
    double elapsed_seconds_ = 0.0;
    double moving_seconds_ = 0.0;
    double engine_running_seconds_ = 0.0;

    double speed_valid_seconds_ = 0.0;
    double fuel_valid_seconds_ = 0.0;
    double rpm_valid_seconds_ = 0.0;
    uint32_t accepted_samples_ = 0;
    uint32_t ignored_samples_ = 0;

    static double unavailable();
    static double percentage(double valid, double total);
};
