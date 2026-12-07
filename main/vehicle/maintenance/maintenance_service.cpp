#include "maintenance_service.hpp"

#include <cmath>
#include <cstddef>
#include <cstring>

#include "esp_log.h"
#include "nvs.h"

#include "debug_log.hpp"

static constexpr const char *TAG = "MAINTENANCE";

namespace {
constexpr const char *NVS_NAMESPACE = "corsair_mt";
constexpr const char *KEY_PLAN = "plan";
constexpr const char *KEY_ODO = "odo_m";      // u32, metres
constexpr const char *KEY_ODO_SET = "odo_set"; // u8, user entered a reading
constexpr uint8_t PLAN_VERSION = 1;

// Explicit wire layout; append fields and bump PLAN_VERSION to extend.
struct __attribute__((packed)) ItemRecord
{
    uint8_t used;
    uint8_t kind;
    uint32_t interval_km;
    uint32_t last_service_km;
};

struct __attribute__((packed)) PlanRecord
{
    uint8_t version;
    ItemRecord items[Maintenance::MAX_ITEMS];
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

uint32_t to_meters(double km)
{
    const double m = std::round(km * 1000.0);
    return m <= 0.0 ? 0U : m >= 4294967295.0 ? UINT32_MAX : static_cast<uint32_t>(m);
}
} // namespace

void MaintenanceService::load()
{
    Maintenance::Items items { };
    uint32_t meters = 0;
    uint8_t user_set = 0;

    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK)
    {
        PlanRecord record { };
        std::size_t size = sizeof(record);
        if (nvs_get_blob(h, KEY_PLAN, &record, &size) == ESP_OK)
        {
            const bool ok = size == sizeof(record) && record.version == PLAN_VERSION &&
                            record.crc == checksum(reinterpret_cast<const uint8_t *>(&record), offsetof(PlanRecord, crc));
            if (ok)
            {
                for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
                {
                    Maintenance::Item &item = items[i];
                    item.used = record.items[i].used != 0;
                    item.kind = static_cast<Maintenance::Kind>(record.items[i].kind);
                    item.interval_km = record.items[i].interval_km;
                    item.last_service_km = record.items[i].last_service_km;
                    if (!Maintenance::sanitize(item))
                        item = Maintenance::Item { };
                }
            }
            else
                ESP_LOGW(TAG, "Stored schedule invalid (size=%u), starting empty", static_cast<unsigned>(size));
        }
        nvs_get_u32(h, KEY_ODO, &meters);
        nvs_get_u8(h, KEY_ODO_SET, &user_set);
        nvs_close(h);
    }

    std::lock_guard<std::mutex> guard(lock_);
    items_ = items;
    odometer_km_ = saved_odometer_km_ = meters / 1000.0;
    odometer_set_ = user_set != 0;
    acknowledged_.fill(Maintenance::State::OK);
    ++version_;
    DBG_LOGI(TAG, "Loaded: odometer %.1f km (%s)", odometer_km_, odometer_set_ ? "set" : "not set");
}

void MaintenanceService::on_frame(int64_t time_us, uint16_t speed_kmh)
{
    bool save = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        const double dt = last_frame_us_ > 0 ? (time_us - last_frame_us_) / 1e6 : 0.0;
        last_frame_us_ = time_us;
        if (dt <= 0.0 || dt > MAX_FRAME_GAP_S || speed_kmh > MAX_SPEED_KMH)
            return;
        odometer_km_ += speed_kmh * dt / 3600.0;
        save = odometer_km_ - saved_odometer_km_ >= SAVE_EVERY_KM;
    }
    if (save)
        persist_odometer(false);
}

void MaintenanceService::on_link_lost()
{
    bool save = false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        last_frame_us_ = 0;
        // Anything under 10 m is not worth a flash write.
        save = odometer_km_ - saved_odometer_km_ >= 0.01;
    }
    if (save)
        persist_odometer(false);
}

void MaintenanceService::evaluate_locked(std::array<Maintenance::State, Maintenance::MAX_ITEMS> &states) const
{
    const auto odometer = static_cast<uint32_t>(odometer_km_);
    for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
        states[i] = Maintenance::evaluate(items_[i], odometer).state;
}

MaintenanceService::Snapshot MaintenanceService::snapshot()
{
    std::lock_guard<std::mutex> guard(lock_);
    Snapshot s;
    s.odometer_km = static_cast<uint32_t>(odometer_km_);
    s.odometer_set = odometer_set_;
    s.items = items_;
    s.version = version_;
    std::array<Maintenance::State, Maintenance::MAX_ITEMS> states { };
    evaluate_locked(states);
    for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
    {
        // An item that got better (serviced) must notify again next time.
        if (states[i] < acknowledged_[i])
            acknowledged_[i] = states[i];
        if (states[i] > acknowledged_[i])
            s.pending_mask |= static_cast<uint8_t>(1U << i);
    }
    return s;
}

uint32_t MaintenanceService::odometer_km() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return static_cast<uint32_t>(odometer_km_);
}

void MaintenanceService::acknowledge()
{
    std::lock_guard<std::mutex> guard(lock_);
    evaluate_locked(acknowledged_);
}

bool MaintenanceService::set_odometer(uint32_t km)
{
    if (km > Maintenance::MAX_KM)
        return false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        odometer_km_ = km;
        odometer_set_ = true;
        ++version_;
    }
    return persist_odometer(true);
}

bool MaintenanceService::save_item(std::size_t slot, const Maintenance::Item &in)
{
    if (slot >= Maintenance::MAX_ITEMS)
        return false;
    Maintenance::Item item = in;
    item.used = true;
    Maintenance::sanitize(item);

    {
        std::lock_guard<std::mutex> guard(lock_);
        items_[slot] = item;
        acknowledged_[slot] = Maintenance::State::OK; // re-evaluate the notice
        ++version_;
    }
    return persist_items();
}

bool MaintenanceService::remove_item(std::size_t slot)
{
    if (slot >= Maintenance::MAX_ITEMS)
        return false;
    {
        std::lock_guard<std::mutex> guard(lock_);
        items_[slot] = Maintenance::Item { };
        acknowledged_[slot] = Maintenance::State::OK;
        ++version_;
    }
    return persist_items();
}

std::size_t MaintenanceService::free_slot()
{
    std::lock_guard<std::mutex> guard(lock_);
    for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
        if (!items_[i].used)
            return i;
    return Maintenance::MAX_ITEMS;
}

bool MaintenanceService::persist_items()
{
    std::lock_guard<std::mutex> flash(flash_lock_);
    PlanRecord record { };
    record.version = PLAN_VERSION;
    {
        std::lock_guard<std::mutex> guard(lock_);
        for (std::size_t i = 0; i < Maintenance::MAX_ITEMS; ++i)
        {
            record.items[i].used = items_[i].used ? 1 : 0;
            record.items[i].kind = static_cast<uint8_t>(items_[i].kind);
            record.items[i].interval_km = items_[i].interval_km;
            record.items[i].last_service_km = items_[i].last_service_km;
        }
    }
    record.crc = checksum(reinterpret_cast<const uint8_t *>(&record), offsetof(PlanRecord, crc));

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK)
    {
        err = nvs_set_blob(h, KEY_PLAN, &record, sizeof(record));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Schedule save failed: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

bool MaintenanceService::persist_odometer(bool user_set)
{
    std::lock_guard<std::mutex> flash(flash_lock_);
    uint32_t meters = 0;
    {
        std::lock_guard<std::mutex> guard(lock_);
        saved_odometer_km_ = odometer_km_;
        meters = to_meters(odometer_km_);
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK)
    {
        err = nvs_set_u32(h, KEY_ODO, meters);
        if (err == ESP_OK && user_set) err = nvs_set_u8(h, KEY_ODO_SET, 1);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Odometer save failed: %s", esp_err_to_name(err));
    return err == ESP_OK;
}
