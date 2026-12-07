#include "vehicle_analytics.hpp"

#include <cmath>
#include <cstdio>

#include "esp_log.h"
#include "nvs.h"

#include "debug_log.hpp"

static constexpr const char *TAG = "ANALYTICS";

namespace {
constexpr const char *NVS_NAMESPACE = "corsair_an";
constexpr const char *NVS_PERF = "perf_best";
constexpr const char *NVS_MIX = "mix_grid";
// 2: BLM now from byte 16 (v1 maps summed the cell number, byte 15).
constexpr uint8_t MIX_VERSION = 2;
constexpr const char *NVS_BATTERY = "bat_hist";
constexpr uint8_t BATTERY_VERSION = 1;

struct BatteryBlob
{
    uint8_t version;
    uint8_t count;
    BatteryMonitor::History starts;
};

struct MixBlob
{
    uint8_t version;
    MixtureMap::Grid grid;
};

template <typename T>
bool load_blob(const char *key, T &out)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return false;
    size_t size = sizeof(T);
    const bool ok = nvs_get_blob(h, key, &out, &size) == ESP_OK && size == sizeof(T);
    nvs_close(h);
    return ok;
}

template <typename T>
void save_blob(const char *key, const T &value)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, key, &value, sizeof(T)) == ESP_OK)
        nvs_commit(h);
    else
        ESP_LOGW(TAG, "Could not save %s", key);
    nvs_close(h);
}
} // namespace

esp_err_t VehicleAnalytics::start(DataLogger::SdAccess sd, bool sd_present)
{
    load_persisted();
    maintenance_.load();
    fuel_tank_.load();
    return logger_.start(sd, sd_present);
}

void VehicleAnalytics::load_persisted()
{
    std::array<PerformanceTimer::Result, PerformanceTimer::COUNT> best { };
    if (load_blob(NVS_PERF, best))
        performance_.set_best(best);
    MixBlob blob { };
    if (load_blob(NVS_MIX, blob) && blob.version == MIX_VERSION)
        mixture_.set_grid(blob.grid);
    BatteryBlob battery { };
    if (load_blob(NVS_BATTERY, battery) && battery.version == BATTERY_VERSION)
        battery_.set_history(battery.starts, battery.count);
}

void VehicleAnalytics::save_performance()
{
    std::array<PerformanceTimer::Result, PerformanceTimer::COUNT> best;
    {
        std::lock_guard<std::mutex> guard(lock_);
        best = performance_.best();
    }
    save_blob(NVS_PERF, best);
}

void VehicleAnalytics::save_mixture()
{
    // 776 bytes: copy under the lock, write to flash without it.
    static MixBlob blob;
    {
        std::lock_guard<std::mutex> guard(lock_);
        blob.version = MIX_VERSION;
        blob.grid = mixture_.grid();
        mixture_dirty_ = false;
    }
    save_blob(NVS_MIX, blob);
}

void VehicleAnalytics::save_battery()
{
    BatteryBlob blob { };
    {
        std::lock_guard<std::mutex> guard(lock_);
        blob.version = BATTERY_VERSION;
        blob.count = static_cast<uint8_t>(battery_.history_count());
        blob.starts = battery_.history();
    }
    save_blob(NVS_BATTERY, blob);
}

void VehicleAnalytics::on_frame(const TelemetryFrame &f)
{
    bool new_best = false;
    bool save_mix = false;
    bool save_bat = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        const int64_t now = f.time_us;
        const float dt = last_frame_us_ > 0 ? static_cast<float>(now - last_frame_us_) / 1e6f : 0.0f;
        last_frame_us_ = now;
        link_lost_ = false;
        last_values_ = f.m;

        // ---- Alarms ------------------------------------------------------
        const uint8_t before = alarm_monitor_.active();
        const uint8_t active = alarm_monitor_.update(f);
        const uint8_t raised = static_cast<uint8_t>(active & ~before);
        unacknowledged_ = static_cast<uint8_t>((unacknowledged_ | raised) & active);
        for (std::size_t i = 0; i < AlarmMonitor::COUNT; ++i)
        {
            const auto alarm = static_cast<AlarmMonitor::Alarm>(i);
            if (!(raised & AlarmMonitor::bit(alarm))) continue;
            char value[16] = "";
            AlarmMonitor::describe(alarm, f.m, value, sizeof(value));
            char text[40]; // the log keeps 28 characters: "! MISTURA POBRE O2 0.42 V"
            std::snprintf(text, sizeof(text), "! %s %s", AlarmMonitor::name(alarm), value);
            logger_.log_event(now, text);
            DBG_LOGI(TAG, "%s", text);
        }

        // ---- Performance timers --------------------------------------------
        performance_.update(static_cast<float>(f.m.speed), now);
        PerformanceTimer::Test test;
        PerformanceTimer::Result result;
        if (performance_.take_new_result(test, result))
        {
            char text[40];
            if (std::isfinite(result.extra))
                std::snprintf(text, sizeof(text), "%s %.2f s (%.0f %s)", PerformanceTimer::name(test),
                              static_cast<double>(result.seconds), static_cast<double>(result.extra),
                              test == PerformanceTimer::Test::QUARTER ? "km/h" : "m");
            else
                std::snprintf(text, sizeof(text), "%s %.2f s", PerformanceTimer::name(test),
                              static_cast<double>(result.seconds));
            logger_.log_event(now, text);
            DBG_LOGI(TAG, "Timer: %s", text);
            const auto i = static_cast<std::size_t>(test);
            new_best = performance_.best()[i].seconds == result.seconds;
        }

        // ---- Battery / charging --------------------------------------------------
        save_bat = battery_.update(now, f.m.rpm, f.m.battery_voltage);

        // ---- Mixture / BLM map ------------------------------------------------
        if (mixture_.update(f, dt) >= 0 && dt > 0.0f)
            mixture_dirty_ = true;

        // ---- Datalogger (records only while started by hand) ---------------------
        logger_.push(f, active, marker_pending_.exchange(false));

        // ---- Persist the map when the engine stops -----------------------------
        const bool running = f.m.rpm >= RUNNING_RPM;
        if (running)
        {
            last_running_us_ = now;
            engine_running_ = true;
        }
        else if (engine_running_ && now - last_running_us_ > ENGINE_OFF_SAVE_S * 1000000)
        {
            engine_running_ = false;
            save_mix = mixture_dirty_;
        }
    }
    // Flash writes outside the lock (and only on rare events).
    if (new_best) save_performance();
    if (save_mix) save_mixture();
    if (save_bat) save_battery();
    maintenance_.on_frame(f.time_us, f.m.speed);
    fuel_tank_.on_frame(f.time_us, f.fuel_lph);
}

void VehicleAnalytics::poll(int64_t now_us)
{
    bool save_mix = false;
    bool save_bat = false;
    bool lost_now = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        const bool silent = last_frame_us_ == 0 || now_us - last_frame_us_ > LINK_LOST_S * 1000000;
        if (silent && !link_lost_)
        {
            // Stale data: no alarm or timer may continue on it.
            link_lost_ = true;
            lost_now = true;
            alarm_monitor_.reset();
            unacknowledged_ = 0;
            performance_.interrupt();
            save_bat = battery_.link_lost();
            // The ECU went quiet (key off?): keep what the map learned.
            save_mix = mixture_dirty_;
            engine_running_ = false;
        }
    }
    if (save_mix) save_mixture();
    if (save_bat) save_battery();
    // Key off is the last chance to keep the distance driven since the
    // previous odometer save.
    if (lost_now)
    {
        maintenance_.on_link_lost();
        fuel_tank_.on_link_lost();
    }
}

void VehicleAnalytics::acknowledge_alarms()
{
    std::lock_guard<std::mutex> guard(lock_);
    unacknowledged_ = 0;
}

void VehicleAnalytics::reset_performance()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        performance_.reset_best();
    }
    save_performance();
}

void VehicleAnalytics::reset_mixture()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        mixture_.reset();
    }
    save_mixture();
}

VehicleAnalytics::AlarmState VehicleAnalytics::alarms() const
{
    std::lock_guard<std::mutex> guard(lock_);
    AlarmState s;
    s.active = alarm_monitor_.active();
    s.unacknowledged = unacknowledged_;
    s.values = last_values_;
    return s;
}

BatteryMonitor::Snapshot VehicleAnalytics::battery() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return battery_.snapshot();
}

void VehicleAnalytics::acknowledge_battery()
{
    std::lock_guard<std::mutex> guard(lock_);
    battery_.acknowledge();
}

PerformanceTimer::Snapshot VehicleAnalytics::performance() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return performance_.snapshot();
}

void VehicleAnalytics::mixture(MixtureMap::Grid &grid, int &live_cell) const
{
    std::lock_guard<std::mutex> guard(lock_);
    grid = mixture_.grid();
    live_cell = link_lost_ ? -1 : mixture_.live_cell();
}
