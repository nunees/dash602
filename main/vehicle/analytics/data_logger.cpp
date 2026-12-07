#include "data_logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_timer.h"
#include "nvs.h"

#include "debug_log.hpp"

static constexpr const char *TAG = "DATALOGGER";

namespace {
constexpr const char *SD_ROOT = "/sdcard/LOGS";
constexpr const char *FLASH_ROOT = "/flash";
constexpr const char *FLASH_LABEL = "storage";
constexpr const char *NVS_NAMESPACE = "corsair_log";
constexpr const char *NVS_SEQ = "seq";
constexpr const char *NVS_RECENT = "recent";
constexpr const char *NVS_RAW = "raw";

constexpr uint32_t POLL_MS = 200;
constexpr uint32_t DRAIN_EVERY = 5;           // x POLL_MS = 1 s between flash writes
constexpr uint32_t USAGE_EVERY = 10;          // x POLL_MS = 2 s between usage checks
constexpr uint8_t START_LIMIT_PERCENT = 85;   // refuse to start above this
constexpr uint8_t STOP_LIMIT_PERCENT = 95;    // stop recording above this

constexpr const char *LOG_HEADER =
    "Time,RPM,DesiredRPM,Speed_kmh,TPS_pct,TPS_V,MAP_kPa,MAP_V,O2_V,O2_Rich,InjPW_ms,Advance_deg,IAC_steps,"
    "O2_Integrator,STFT_pct,BLM,LTFT_pct,BLM_Cell,Knock,Coolant_C,IAT_C,Battery_V,Baro_kPa,"
    "FuelFlow_Lh,Fan,Pump,Alarms,Marker\n";
constexpr const char *SESSIONS_HEADER =
    "Session,Duration_s,Distance_km,MaxRPM,MaxSpeed_kmh,MaxCoolant_C,MinBattery_V,Alarms,Markers\n";
constexpr const char *EVENTS_HEADER = "Session,Time_s,Event\n";

// RAWnnnnn.CSV header: Time,Marker,B00..B46,ChecksumOK (bytes in hex).
void write_raw_header(FILE *f)
{
    std::fputs("Time,Marker", f);
    for (int i = 0; i < 47; ++i)
        std::fprintf(f, ",B%02d", i);
    std::fputs(",ChecksumOK\n", f);
}

static_assert(offsetof(Datalink::EcuTelemetryData, injector_pulse) == 12, "frame body must start at byte 12");
static_assert(offsetof(Datalink::EcuTelemetryData, atmospheric_pressure) == 40, "frame body must end at byte 40");

bool exists(const char *path)
{
    struct stat st { };
    return stat(path, &st) == 0;
}

std::size_t file_size(const char *path)
{
    struct stat st { };
    return stat(path, &st) == 0 ? static_cast<std::size_t>(st.st_size) : 0;
}

// Opens for append; writes `header` first when the file is new.
FILE *open_append(const char *path, const char *header)
{
    const bool fresh = !exists(path);
    FILE *f = std::fopen(path, "a");
    if (f && fresh)
        std::fputs(header, f);
    return f;
}

// RECnnnnn.BIN files on flash, oldest first.
std::vector<uint32_t> pending_recordings()
{
    std::vector<uint32_t> numbers;
    if (DIR *dir = opendir(FLASH_ROOT))
    {
        while (dirent *entry = readdir(dir))
        {
            unsigned long n = 0;
            char ext[8] = "";
            if (std::sscanf(entry->d_name, "REC%5lu.%3s", &n, ext) == 2 && std::strcmp(ext, "BIN") == 0)
                numbers.push_back(static_cast<uint32_t>(n));
        }
        closedir(dir);
    }
    std::sort(numbers.begin(), numbers.end());
    return numbers;
}

void rec_path(char (&out)[40], uint32_t number)
{
    std::snprintf(out, sizeof(out), "%s/REC%05lu.BIN", FLASH_ROOT, static_cast<unsigned long>(number));
}
} // namespace

esp_err_t DataLogger::start(SdAccess sd, bool sd_present)
{
    if (task_)
        return ESP_ERR_INVALID_STATE;
    static_assert(sizeof(Entry) == 38, "unexpected log entry size");
    ring_ = static_cast<Entry *>(heap_caps_malloc(sizeof(Entry) * CAPACITY, MALLOC_CAP_8BIT));
    if (!ring_)
    {
        ESP_LOGE(TAG, "No memory for the log buffer");
        return ESP_ERR_NO_MEM;
    }
    sd_ = sd;
    sd_present_ = sd_present;
    load_records();

    if (xTaskCreate(&DataLogger::task_entry, "datalogger", 6144, this, 1, &task_) != pdPASS)
    {
        task_ = nullptr;
        heap_caps_free(ring_);
        ring_ = nullptr;
        return ESP_FAIL;
    }
    return ESP_OK;
}

// ---------------------------------------------------------------------------
// Producer side (telemetry task)
// ---------------------------------------------------------------------------

bool DataLogger::push_entry(const Entry &entry)
{
    if (!ring_)
        return false;
    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t tail = tail_.load(std::memory_order_acquire);
    if (head - tail >= CAPACITY)
    {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    ring_[head % CAPACITY] = entry;
    head_.store(head + 1, std::memory_order_release);
    return true;
}

void DataLogger::push(const TelemetryFrame &frame, uint8_t alarms, bool marker)
{
    if (!recording_.load(std::memory_order_acquire))
        return;
    Entry e { };
    e.kind = DATA;
    e.alarms = alarms;
    e.marker = marker ? 1 : 0;
    const int64_t ms = (frame.time_us - start_us_.load()) / 1000;
    e.t_ms = static_cast<uint32_t>(std::max<int64_t>(ms, 0));
    e.fuel_clph = std::isfinite(frame.fuel_lph) && frame.fuel_lph >= 0.0f && frame.fuel_lph < 600.0f
                      ? static_cast<uint16_t>(std::lround(frame.fuel_lph * 100.0f))
                      : 0xFFFF;
    const auto *bytes = reinterpret_cast<const uint8_t *>(&frame.raw);
    std::memcpy(e.body, bytes + BODY_OFFSET, sizeof(e.body));
    if (!push_entry(e) || !raw_active_.load(std::memory_order_relaxed))
        return;

    // RAW: the rest of the packet (bytes 0..11 and 41..46), same timestamp.
    Entry rest { };
    rest.kind = RAW_REST;
    rest.t_ms = e.t_ms;
    std::memcpy(rest.body, bytes, REST_HEAD);
    std::memcpy(rest.body + REST_HEAD, bytes + TAIL_OFFSET, REST_TAIL);
    push_entry(rest);
}

void DataLogger::log_event(int64_t time_us, const char *text)
{
    if (!text || !recording_.load(std::memory_order_acquire))
        return;
    Entry e { };
    e.kind = EVENT;
    const int64_t ms = (time_us - start_us_.load()) / 1000;
    e.t_ms = static_cast<uint32_t>(std::max<int64_t>(ms, 0));
    std::strncpy(reinterpret_cast<char *>(e.body), text, sizeof(e.body) - 1);
    push_entry(e);
}

DataLogger::Status DataLogger::status() const
{
    std::lock_guard<std::mutex> guard(status_lock_);
    Status s = status_;
    s.recording = recording_.load();
    s.dropped = dropped_.load();
    s.raw_enabled = raw_setting_.load();
    s.raw_recording = s.recording && raw_active_.load();
    if (s.recording)
    {
        const int64_t us = esp_timer_get_time() - start_us_.load();
        s.elapsed_s = static_cast<uint32_t>(std::max<int64_t>(us, 0) / 1000000);
    }
    return s;
}

void DataLogger::set_result(Result result)
{
    std::lock_guard<std::mutex> guard(status_lock_);
    status_.last_result = result;
}

// ---------------------------------------------------------------------------
// Logger task
// ---------------------------------------------------------------------------

void DataLogger::task_entry(void *arg)
{
    static_cast<DataLogger *>(arg)->run();
    vTaskDelete(nullptr);
}

void DataLogger::run()
{
    // Mount the flash once at boot (first use formats it: slow, but here
    // and not when the user presses INICIAR).
    const bool flash = mount_flash();
    const uint32_t pending = flash ? count_pending() : 0;
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.flash_ok = flash;
        status_.pending = pending;
        status_.state = State::IDLE;
    }
    refresh_flash_usage();
    DBG_LOGI(TAG, "Datalogger ready (%lu recording(s) waiting for SD)", static_cast<unsigned long>(pending));

    uint32_t tick = 0;
    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        ++tick;
        apply_raw_request();

        if (recording_.load())
        {
            const uint32_t used = head_.load(std::memory_order_acquire) - tail_.load();
            if (tick % DRAIN_EVERY == 0 || used >= CAPACITY / 2)
                drain();
            if (tick % USAGE_EVERY == 0)
                refresh_flash_usage();
            if (stop_request_.exchange(false))
                end_recording(Result::NONE);
            else if (status().flash_used_percent >= STOP_LIMIT_PERCENT)
                end_recording(Result::FLASH_FULL);
            start_request_.store(false);
            continue;
        }

        stop_request_.store(false);
        if (start_request_.exchange(false))
            begin_recording();
        else if (export_request_.exchange(false))
            export_all();
    }
}

void DataLogger::apply_raw_request()
{
    const int8_t request = raw_request_.exchange(-1);
    if (request < 0 || (request == 1) == raw_setting_.load())
        return;
    raw_setting_.store(request == 1);
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK)
    {
        nvs_set_u8(h, NVS_RAW, request == 1 ? 1 : 0);
        nvs_commit(h);
        nvs_close(h);
    }
    DBG_LOGI(TAG, "Raw packet logging %s (next recording)", request == 1 ? "on" : "off");
}

bool DataLogger::mount_flash()
{
    if (flash_mounted_)
        return true;
    esp_vfs_spiffs_conf_t conf { };
    conf.base_path = FLASH_ROOT;
    conf.partition_label = FLASH_LABEL;
    conf.max_files = 3;
    conf.format_if_mount_failed = true;
    const esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Flash log storage failed: %s", esp_err_to_name(err));
        return false;
    }
    flash_mounted_ = true;
    return true;
}

void DataLogger::refresh_flash_usage()
{
    size_t total = 0, used = 0;
    if (!flash_mounted_ || esp_spiffs_info(FLASH_LABEL, &total, &used) != ESP_OK || total == 0)
        return;
    std::lock_guard<std::mutex> guard(status_lock_);
    status_.flash_used_percent = static_cast<uint8_t>(std::min<size_t>(100, used * 100 / total));
}

uint32_t DataLogger::count_pending()
{
    return static_cast<uint32_t>(pending_recordings().size());
}

void DataLogger::begin_recording()
{
    if (!mount_flash())
    {
        set_result(Result::FLASH_ERROR);
        return;
    }
    refresh_flash_usage();
    if (status().flash_used_percent >= START_LIMIT_PERCENT)
    {
        ESP_LOGW(TAG, "Internal log memory full; export to SD first");
        set_result(Result::FLASH_FULL);
        return;
    }

    // Next number, persisted so file names never repeat.
    uint32_t seq = 0;
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK)
    {
        nvs_get_u32(h, NVS_SEQ, &seq);
        ++seq;
        nvs_set_u32(h, NVS_SEQ, seq);
        nvs_commit(h);
        nvs_close(h);
    }

    char path[40];
    rec_path(path, seq);
    rec_file_ = std::fopen(path, "wb");
    if (!rec_file_)
    {
        ESP_LOGE(TAG, "Cannot create %s", path);
        set_result(Result::FLASH_ERROR);
        return;
    }
    rec_number_ = seq;
    rec_samples_ = 0;

    // Drop anything left from a previous recording, then open the gate.
    tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
    dropped_.store(0);
    start_us_.store(esp_timer_get_time());
    raw_active_.store(raw_setting_.load());
    recording_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.state = State::RECORDING;
        status_.session = seq;
        status_.total_sessions = seq;
        status_.samples = 0;
        status_.last_result = Result::NONE;
    }
    DBG_LOGI(TAG, "Recording %lu started%s", static_cast<unsigned long>(seq),
             raw_active_.load() ? " (with raw packets)" : "");
}

void DataLogger::drain()
{
    if (!rec_file_)
        return;
    uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);
    bool failed = false;
    while (tail != head && !failed)
    {
        // Write contiguous runs of the ring straight from its memory.
        const uint32_t index = tail % CAPACITY;
        const uint32_t run = std::min<uint32_t>(head - tail, CAPACITY - index);
        for (uint32_t i = 0; i < run; ++i)
            if (ring_[index + i].kind == DATA) ++rec_samples_;
        failed = std::fwrite(&ring_[index], sizeof(Entry), run, rec_file_) != run;
        tail += run;
        tail_.store(tail, std::memory_order_release);
    }
    std::fflush(rec_file_);
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.samples = rec_samples_;
    }
    if (failed)
    {
        ESP_LOGE(TAG, "Flash write failed; recording stopped");
        end_recording(Result::FLASH_ERROR);
    }
}

void DataLogger::end_recording(Result reason)
{
    recording_.store(false, std::memory_order_release);
    vTaskDelay(pdMS_TO_TICKS(20)); // let an in-flight push land
    if (reason == Result::NONE)
        drain();
    if (rec_file_)
    {
        std::fclose(rec_file_);
        rec_file_ = nullptr;
    }
    refresh_flash_usage();
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.state = State::IDLE;
        status_.pending = count_pending();
        if (reason != Result::NONE)
            status_.last_result = reason;
    }
    DBG_LOGI(TAG, "Recording %lu stopped: %lu samples", static_cast<unsigned long>(rec_number_),
             static_cast<unsigned long>(rec_samples_));
    // Hand it to the SD card right away when one was detected at boot.
    if (sd_present_)
        export_all();
}

// ---------------------------------------------------------------------------
// Export to SD (one bus switch for everything pending)
// ---------------------------------------------------------------------------

void DataLogger::export_all()
{
    const std::vector<uint32_t> numbers = pending_recordings();
    if (numbers.empty())
        return;
    std::size_t total = 0;
    for (uint32_t n : numbers)
    {
        char path[40];
        rec_path(path, n);
        total += file_size(path);
    }
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.state = State::EXPORTING;
        status_.export_percent = 0;
    }

    Result result = Result::EXPORTED;
    bool acquired = sd_.acquire && sd_.acquire(sd_.ctx) == ESP_OK;
    if (acquired)
    {
        mkdir(SD_ROOT, 0775); // EEXIST is fine
        acquired = exists(SD_ROOT);
    }
    if (!acquired)
    {
        ESP_LOGW(TAG, "SD card unavailable; %u recording(s) kept in flash", static_cast<unsigned>(numbers.size()));
        result = Result::NO_SD;
    }
    else
    {
        std::size_t done = 0;
        for (uint32_t n : numbers)
        {
            char path[40];
            rec_path(path, n);
            if (!export_one(path, n, done, total))
            {
                result = Result::WRITE_ERROR;
                break;
            }
            unlink(path); // only after the CSV is complete
            std::lock_guard<std::mutex> guard(status_lock_);
            status_.last_exported = n;
        }
    }
    // Always hand SPI3 back to the touchscreen, even after a failed mount.
    if (sd_.release)
        sd_.release(sd_.ctx);

    refresh_flash_usage();
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        status_.state = State::IDLE;
        status_.pending = count_pending();
        status_.last_result = result;
        status_.export_percent = 100;
    }
    if (result == Result::EXPORTED)
        save_records();
}

bool DataLogger::export_one(const char *bin_path, uint32_t number, std::size_t &done, std::size_t total)
{
    FILE *in = std::fopen(bin_path, "rb");
    if (!in)
        return false;
    char path[48];
    std::snprintf(path, sizeof(path), "%s/LOG%05lu.CSV", SD_ROOT, static_cast<unsigned long>(number));
    FILE *csv = std::fopen(path, "w");
    if (!csv)
    {
        std::fclose(in);
        ESP_LOGE(TAG, "Cannot create %s", path);
        return false;
    }
    setvbuf(csv, nullptr, _IOFBF, 4096);
    std::fputs(LOG_HEADER, csv);

    std::snprintf(path, sizeof(path), "%s/EVENTS.CSV", SD_ROOT);
    FILE *events = nullptr; // opened on the first event only
    FILE *raw = nullptr;    // RAWnnnnn.CSV, opened on the first RAW_REST entry
    Entry last_data { };
    bool has_data = false;

    Summary s { };
    bool ok = true;
    std::size_t n = 0;
    while ((n = std::fread(chunk_, sizeof(Entry), CHUNK, in)) > 0)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const Entry &e = chunk_[i];
            if (e.kind == DATA)
            {
                write_csv_line(csv, e, s);
                last_data = e;
                has_data = true;
            }
            else if (e.kind == RAW_REST && has_data && last_data.t_ms == e.t_ms)
            {
                if (!raw)
                {
                    char raw_path[48];
                    std::snprintf(raw_path, sizeof(raw_path), "%s/RAW%05lu.CSV", SD_ROOT, static_cast<unsigned long>(number));
                    raw = std::fopen(raw_path, "w");
                    if (raw)
                    {
                        setvbuf(raw, nullptr, _IOFBF, 4096);
                        write_raw_header(raw);
                    }
                }
                if (raw)
                {
                    // Rebuild the full 47-byte packet from both entries.
                    uint8_t frame[EcuDecoder::FRAME_SIZE];
                    std::memcpy(frame, e.body, REST_HEAD);
                    std::memcpy(frame + BODY_OFFSET, last_data.body, sizeof(last_data.body));
                    std::memcpy(frame + TAIL_OFFSET, e.body + REST_HEAD, REST_TAIL);
                    int n_chars = std::snprintf(line_, sizeof(line_), "%.3f,%u", e.t_ms / 1000.0,
                                                static_cast<unsigned>(last_data.marker));
                    for (std::size_t b = 0; b < sizeof(frame); ++b)
                        n_chars += std::snprintf(line_ + n_chars, sizeof(line_) - n_chars, ",%02X", frame[b]);
                    std::snprintf(line_ + n_chars, sizeof(line_) - n_chars, ",%d\n",
                                  EcuDecoder::checksum_valid(frame, sizeof(frame)) ? 1 : 0);
                    std::fputs(line_, raw);
                }
            }
            else if (e.kind == EVENT)
            {
                if (!events) events = open_append(path, EVENTS_HEADER);
                if (events)
                {
                    char text[sizeof(e.body) + 1] { };
                    std::memcpy(text, e.body, sizeof(e.body));
                    std::fprintf(events, "%lu,%.1f,%s\n", static_cast<unsigned long>(number), e.t_ms / 1000.0, text);
                }
            }
        }
        if (std::ferror(csv)) { ok = false; break; }
        done += n * sizeof(Entry);
        {
            std::lock_guard<std::mutex> guard(status_lock_);
            status_.export_percent = static_cast<uint8_t>(total ? std::min<std::size_t>(99, done * 100 / total) : 99);
        }
        vTaskDelay(1); // let the idle task feed the watchdog
    }
    std::fclose(in);
    if (events) std::fclose(events);
    if (raw && std::fclose(raw) != 0) ok = false;
    if (std::fclose(csv) != 0) ok = false;
    if (!ok)
    {
        ESP_LOGE(TAG, "Writing LOG%05lu.CSV failed", static_cast<unsigned long>(number));
        return false;
    }

    std::snprintf(path, sizeof(path), "%s/SESSIONS.CSV", SD_ROOT);
    if (FILE *f = open_append(path, SESSIONS_HEADER))
    {
        std::fprintf(f, "%lu,%.1f,%.2f,%u,%u,%.1f,%.1f,%u,%lu\n",
                     static_cast<unsigned long>(number), s.last_t_ms / 1000.0, s.distance_km,
                     static_cast<unsigned>(s.max_rpm), static_cast<unsigned>(s.max_speed),
                     static_cast<double>(s.max_coolant > -100.0f ? s.max_coolant : 0.0f),
                     static_cast<double>(s.min_battery < 100.0f ? s.min_battery : 0.0f),
                     static_cast<unsigned>(s.alarms), static_cast<unsigned long>(s.markers));
        std::fclose(f);
    }
    DBG_LOGI(TAG, "Exported LOG%05lu.CSV: %.1f min, %.2f km, %lu samples", static_cast<unsigned long>(number),
             s.last_t_ms / 60000.0, s.distance_km, static_cast<unsigned long>(s.samples));

    // Statistics page history: newest first.
    std::lock_guard<std::mutex> guard(status_lock_);
    auto &r = status_.recent;
    const std::size_t count = std::min(status_.recent_count + 1, MAX_RECORDS);
    for (std::size_t i = count - 1; i > 0; --i) r[i] = r[i - 1];
    r[0] = SessionRecord { number, s.last_t_ms / 1000, static_cast<float>(s.distance_km) };
    status_.recent_count = count;
    ++status_.recent_version;
    return true;
}

void DataLogger::write_csv_line(FILE *file, const Entry &e, Summary &s)
{
    // Rebuild the frame and decode it with the same formulas as the UI.
    Datalink::EcuTelemetryData raw { };
    raw.block_size = 0x2E;
    raw.data_type = 0xFC;
    std::memcpy(reinterpret_cast<uint8_t *>(&raw) + BODY_OFFSET, e.body, sizeof(e.body));
    EcuMeasurements m { };
    if (!EcuDecoder::decode(raw, m))
        return;

    if (s.samples > 0 && e.t_ms > s.last_t_ms)
    {
        const double dt = (e.t_ms - s.last_t_ms) / 1000.0;
        if (dt < 2.0)
            s.distance_km += m.speed * dt / 3600.0;
    }
    ++s.samples;
    s.last_t_ms = e.t_ms;
    s.max_rpm = std::max(s.max_rpm, m.rpm);
    s.max_speed = std::max(s.max_speed, m.speed);
    if (std::isfinite(m.coolant) && m.coolant < 150.0f) s.max_coolant = std::max(s.max_coolant, m.coolant);
    if (m.rpm >= 800 && std::isfinite(m.battery_voltage) && m.battery_voltage > 5.0f)
        s.min_battery = std::min(s.min_battery, m.battery_voltage);
    s.alarms |= e.alarms;
    s.markers += e.marker;

    char fuel[12] = "";
    if (e.fuel_clph != 0xFFFF)
        std::snprintf(fuel, sizeof(fuel), "%.2f", e.fuel_clph / 100.0);

    std::snprintf(line_, sizeof(line_),
                  "%.3f,%u,%u,%u,%.1f,%.2f,%.1f,%.2f,%.3f,%d,%.2f,%.1f,%.0f,%u,%.1f,%u,%.1f,%u,%u,"
                  "%.1f,%.1f,%.1f,%.1f,%s,%d,%d,%u,%u\n",
                  e.t_ms / 1000.0, static_cast<unsigned>(m.rpm), static_cast<unsigned>(m.desired_rpm),
                  static_cast<unsigned>(m.speed),
                  static_cast<double>(m.throttle), static_cast<double>(m.tps_v),
                  static_cast<double>(m.map * 100.0f), static_cast<double>(m.map_v),
                  static_cast<double>(m.oxygen), m.o2_rich ? 1 : 0, static_cast<double>(m.inject_ms),
                  static_cast<double>(m.ign_adv), static_cast<double>(m.iac),
                  static_cast<unsigned>(m.o2_integrator), static_cast<double>(m.stft_percent),
                  static_cast<unsigned>(m.blm), static_cast<double>(m.ltft_percent),
                  static_cast<unsigned>(m.blm_cell), static_cast<unsigned>(m.knock_pulses),
                  static_cast<double>(m.coolant), static_cast<double>(m.air_temp),
                  static_cast<double>(m.battery_voltage), static_cast<double>(m.atm_pressure * 100.0f),
                  fuel, m.fan_on ? 1 : 0, m.fuel_pump_on ? 1 : 0,
                  static_cast<unsigned>(e.alarms), static_cast<unsigned>(e.marker));
    std::fputs(line_, file);
}

void DataLogger::load_records()
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK)
        return;
    uint32_t seq = 0;
    nvs_get_u32(h, NVS_SEQ, &seq);
    uint8_t raw = 0;
    nvs_get_u8(h, NVS_RAW, &raw);
    raw_setting_.store(raw != 0);
    std::array<SessionRecord, MAX_RECORDS> recent { };
    size_t size = sizeof(recent);
    const bool ok = nvs_get_blob(h, NVS_RECENT, recent.data(), &size) == ESP_OK && size % sizeof(SessionRecord) == 0;
    nvs_close(h);

    std::lock_guard<std::mutex> guard(status_lock_);
    status_.total_sessions = seq;
    status_.session = seq;
    if (ok)
    {
        status_.recent = recent;
        status_.recent_count = std::min(size / sizeof(SessionRecord), MAX_RECORDS);
        ++status_.recent_version;
    }
}

void DataLogger::save_records()
{
    std::array<SessionRecord, MAX_RECORDS> recent;
    std::size_t count = 0;
    {
        std::lock_guard<std::mutex> guard(status_lock_);
        recent = status_.recent;
        count = status_.recent_count;
    }
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK)
        return;
    nvs_set_blob(h, NVS_RECENT, recent.data(), count * sizeof(SessionRecord));
    nvs_commit(h);
    nvs_close(h);
}
