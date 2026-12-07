#include "fuel_tank.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "esp_log.h"
#include "nvs.h"

#include "corsair_settings.hpp"
#include "debug_log.hpp"

static constexpr const char *TAG = "FUEL_TANK";

namespace {
constexpr const char *NVS_NAMESPACE = "corsair_fl";
constexpr const char *KEY_STATE = "state";
constexpr const char *KEY_HISTORY = "history";
constexpr uint8_t STATE_VERSION = 1;
constexpr uint8_t HISTORY_VERSION = 1;

constexpr uint8_t FLAG_LEVEL_KNOWN = 0x01;
constexpr uint8_t FLAG_FULL_BASELINE = 0x02;

// Explicit wire layouts; append fields and bump the version to extend.
struct __attribute__((packed)) StateRecord
{
    uint8_t version;
    uint8_t flags;
    float level_l;
    float raw_since_full_l;
    float added_since_full_l;
    uint32_t last_full_odometer_km;
    float last_real_kml;
    uint16_t auto_calibrations;
    uint16_t crc;
};

struct __attribute__((packed)) RecordWire
{
    uint32_t odometer_km;
    float liters;
    uint8_t full;
    float real_kml;
};

struct __attribute__((packed)) HistoryRecord
{
    uint8_t version;
    uint8_t count;
    RecordWire items[FuelTank::HISTORY];
    uint16_t crc;
};

uint16_t checksum(const uint8_t *data, std::size_t length)
{
    uint16_t a = 0, b = 0; // Fletcher-16, as SettingsStore
    for (std::size_t i = 0; i < length; ++i) {
        a = static_cast<uint16_t>((a + data[i]) % 255);
        b = static_cast<uint16_t>((b + a) % 255);
    }
    return static_cast<uint16_t>((b << 8) | a);
}

template <typename T>
bool read_blob(nvs_handle_t h, const char *key, T &out)
{
    std::size_t size = sizeof(T);
    return nvs_get_blob(h, key, &out, &size) == ESP_OK && size == sizeof(T) &&
           out.crc == checksum(reinterpret_cast<const uint8_t *>(&out), offsetof(T, crc));
}

template <typename T>
bool write_blob(const char *key, T &record)
{
    record.crc = checksum(reinterpret_cast<const uint8_t *>(&record), offsetof(T, crc));
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK)
    {
        err = nvs_set_blob(h, key, &record, sizeof(record));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Saving %s failed: %s", key, esp_err_to_name(err));
    return err == ESP_OK;
}

float finite_or(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
} // namespace

void FuelTank::load()
{
    State state { };
    std::array<Record, HISTORY> history { };
    std::size_t count = 0;

    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK)
    {
        StateRecord s { };
        if (read_blob(h, KEY_STATE, s) && s.version == STATE_VERSION)
        {
            state.level_known = (s.flags & FLAG_LEVEL_KNOWN) != 0;
            state.has_full_baseline = (s.flags & FLAG_FULL_BASELINE) != 0;
            state.level_l = std::max(0.0f, finite_or(s.level_l, 0.0f));
            state.raw_since_full_l = std::max(0.0f, finite_or(s.raw_since_full_l, 0.0f));
            state.added_since_full_l = std::max(0.0f, finite_or(s.added_since_full_l, 0.0f));
            state.last_full_odometer_km = s.last_full_odometer_km;
            state.last_real_kml = s.last_real_kml;
            state.auto_calibrations = s.auto_calibrations;
        }
        HistoryRecord r { };
        if (read_blob(h, KEY_HISTORY, r) && r.version == HISTORY_VERSION)
        {
            count = std::min<std::size_t>(r.count, HISTORY);
            for (std::size_t i = 0; i < count; ++i)
            {
                history[i].odometer_km = r.items[i].odometer_km;
                history[i].liters = r.items[i].liters;
                history[i].full = r.items[i].full != 0;
                history[i].real_kml = r.items[i].real_kml;
            }
        }
        nvs_close(h);
    }

    std::lock_guard<std::mutex> guard(lock_);
    state_ = state;
    history_ = history;
    history_count_ = count;
    unsaved_l_ = 0.0f;
    DBG_LOGI(TAG, "Loaded: level %s %.1f L, %u refuels", state_.level_known ? "known" : "unknown",
             static_cast<double>(state_.level_l), static_cast<unsigned>(history_count_));
}

void FuelTank::set_calibration(float calibration)
{
    std::lock_guard<std::mutex> guard(lock_);
    if (std::isfinite(calibration) && calibration > 0.0f)
        calibration_ = calibration;
}

void FuelTank::on_frame(int64_t time_us, float fuel_lph)
{
    bool save = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        const double dt = last_frame_us_ > 0 ? (time_us - last_frame_us_) / 1e6 : 0.0;
        last_frame_us_ = time_us;
        if (dt <= 0.0 || dt > MAX_FRAME_GAP_S || !std::isfinite(fuel_lph) || fuel_lph < 0.0f)
            return;
        const auto used = static_cast<float>(fuel_lph * dt / 3600.0);
        state_.raw_since_full_l += used / calibration_;
        if (state_.level_known)
            state_.level_l = std::max(0.0f, state_.level_l - used);
        unsaved_l_ += used;
        save = unsaved_l_ >= SAVE_EVERY_L;
    }
    if (save)
        persist_state();
}

void FuelTank::on_link_lost()
{
    bool save = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        last_frame_us_ = 0;
        save = unsaved_l_ > 0.01f;
    }
    if (save)
        persist_state();
}

FuelTank::Snapshot FuelTank::snapshot() const
{
    std::lock_guard<std::mutex> guard(lock_);
    Snapshot s;
    s.level_known = state_.level_known;
    s.level_l = state_.level_l;
    s.has_full_baseline = state_.has_full_baseline;
    s.last_real_kml = state_.last_real_kml;
    s.calibration = calibration_;
    s.history_count = static_cast<uint8_t>(history_count_);
    if (history_count_ > 0)
        s.last = history_[0];
    return s;
}

std::size_t FuelTank::history(std::array<Record, HISTORY> &out) const
{
    std::lock_guard<std::mutex> guard(lock_);
    out = history_;
    return history_count_;
}

FuelTank::RefuelOutcome FuelTank::record_refuel(float liters, bool full, float tank_capacity_l, uint32_t odometer_km)
{
    RefuelOutcome out;
    if (!std::isfinite(liters) || liters <= 0.0f || liters > MAX_REFUEL_L)
        return out;
    {
        std::lock_guard<std::mutex> guard(lock_);
        State &s = state_;
        Record record;
        record.odometer_km = odometer_km;
        record.liters = liters;
        record.full = full;

        if (full)
        {
            if (s.has_full_baseline)
            {
                out.measured_l = s.added_since_full_l + liters;
                out.distance_km = odometer_km >= s.last_full_odometer_km
                                      ? static_cast<float>(odometer_km - s.last_full_odometer_km) : 0.0f;
                if (out.distance_km >= MIN_KML_DISTANCE_KM)
                {
                    out.real_kml = out.distance_km / out.measured_l;
                    record.real_kml = out.real_kml;
                    s.last_real_kml = out.real_kml;
                }
                if (out.measured_l < MIN_CALIBRATION_L || s.raw_since_full_l < MIN_CALIBRATION_L)
                    out.calibration = Calibration::TOO_LITTLE;
                else
                {
                    const float measured = out.measured_l / s.raw_since_full_l;
                    if (measured < CorsairSettings::MIN_CAL || measured > CorsairSettings::MAX_CAL)
                        out.calibration = Calibration::OUT_OF_RANGE;
                    else
                    {
                        // First result replaces the manual factor; later ones are
                        // averaged with it to smooth pump top-off differences.
                        const float blended = s.auto_calibrations == 0 ? measured : (calibration_ + measured) / 2.0f;
                        out.new_calibration = std::clamp(std::round(blended * 100.0f) / 100.0f,
                                                         CorsairSettings::MIN_CAL, CorsairSettings::MAX_CAL);
                        out.calibration = Calibration::APPLIED;
                        ++s.auto_calibrations;
                    }
                }
            }
            else
                out.calibration = Calibration::BASELINE;

            // A full tank starts a new window.
            s.has_full_baseline = true;
            s.raw_since_full_l = 0.0f;
            s.added_since_full_l = 0.0f;
            s.last_full_odometer_km = odometer_km;
            s.level_known = true;
            s.level_l = tank_capacity_l;
        }
        else
        {
            out.calibration = Calibration::PARTIAL;
            if (s.has_full_baseline)
                s.added_since_full_l += liters;
            // Without a known level, a partial fill cannot set one.
            if (s.level_known)
                s.level_l = std::min(tank_capacity_l, s.level_l + liters);
        }

        // Newest first; the oldest entry drops off.
        for (std::size_t i = HISTORY - 1; i > 0; --i)
            history_[i] = history_[i - 1];
        history_[0] = record;
        history_count_ = std::min(history_count_ + 1, HISTORY);

        out.level_known = s.level_known;
        out.level_l = s.level_l;
    }
    const bool state_ok = persist_state();
    const bool history_ok = persist_history();
    out.saved = state_ok && history_ok;
    DBG_LOGI(TAG, "Refuel %.2f L (%s) at %lu km: cal result %u", static_cast<double>(liters),
             full ? "full" : "partial", static_cast<unsigned long>(odometer_km),
             static_cast<unsigned>(out.calibration));
    return out;
}

bool FuelTank::persist_state()
{
    std::lock_guard<std::mutex> flash(flash_lock_);
    StateRecord r { };
    {
        std::lock_guard<std::mutex> guard(lock_);
        r.version = STATE_VERSION;
        r.flags = static_cast<uint8_t>((state_.level_known ? FLAG_LEVEL_KNOWN : 0) |
                                       (state_.has_full_baseline ? FLAG_FULL_BASELINE : 0));
        r.level_l = state_.level_l;
        r.raw_since_full_l = state_.raw_since_full_l;
        r.added_since_full_l = state_.added_since_full_l;
        r.last_full_odometer_km = state_.last_full_odometer_km;
        r.last_real_kml = state_.last_real_kml;
        r.auto_calibrations = state_.auto_calibrations;
        unsaved_l_ = 0.0f;
    }
    return write_blob(KEY_STATE, r);
}

bool FuelTank::persist_history()
{
    std::lock_guard<std::mutex> flash(flash_lock_);
    HistoryRecord r { };
    {
        std::lock_guard<std::mutex> guard(lock_);
        r.version = HISTORY_VERSION;
        r.count = static_cast<uint8_t>(history_count_);
        for (std::size_t i = 0; i < history_count_; ++i)
        {
            r.items[i].odometer_km = history_[i].odometer_km;
            r.items[i].liters = history_[i].liters;
            r.items[i].full = history_[i].full ? 1 : 0;
            r.items[i].real_kml = history_[i].real_kml;
        }
    }
    return write_blob(KEY_HISTORY, r);
}
