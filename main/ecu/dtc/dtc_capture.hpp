#pragma once

#include <cstdint>

#include "esp_log.h"
#include "dtc_raw_flags.hpp"
#include "debug_log.hpp"

// Read-only capture for investigation; does not decode numeric GM DTCs.
// Call from ONE FreeRTOS task, outside the LVGL lock.
// Do not call from the ESP-NOW receive callback or an interrupt.
class DtcCapture
{
public:
    bool observe(const Datalink::EcuTelemetryData &data,
                 bool rpm_valid,
                 uint16_t rpm)
    {
        DtcRawFlags::Bytes flags{};
        if (!DtcRawFlags::extract(data, flags))
        {
            if (!invalid_reported_)
            {
                ESP_LOGW(TAG, "Snapshot rejected: expected ALDL prefix 2E FC");
                invalid_reported_ = true;
            }
            return false;
        }
        invalid_reported_ = false;

        const uint32_t now_ms = esp_log_timestamp();
        const int8_t rpm_class = !rpm_valid ? -1 : (rpm == 0 ? 0 : 1);
        const bool first = !initialized_;
        const bool flags_changed = initialized_ && flags != last_flags_;
        const bool rpm_state_changed = initialized_ && rpm_class != last_rpm_class_;
        const bool heartbeat = initialized_ &&
            static_cast<uint32_t>(now_ms - last_log_ms_) >= 5000U;

        // No new information: avoid filling the serial console every 250 ms.
        if (!first && !flags_changed && !rpm_state_changed && !heartbeat)
            return true;

        DBG_LOGI(TAG,
                 "sample_ms=%lu rpm_valid=%u rpm=%u flag_bytes="
                 "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                 static_cast<unsigned long>(now_ms),
                 rpm_valid ? 1U : 0U,
                 static_cast<unsigned>(rpm),
                 static_cast<unsigned>(flags[0]),
                 static_cast<unsigned>(flags[1]),
                 static_cast<unsigned>(flags[2]),
                 static_cast<unsigned>(flags[3]),
                 static_cast<unsigned>(flags[4]),
                 static_cast<unsigned>(flags[5]),
                 static_cast<unsigned>(flags[6]),
                 static_cast<unsigned>(flags[7]),
                 static_cast<unsigned>(flags[8]),
                 static_cast<unsigned>(flags[9]));

        if (flags_changed)
        {
            for (uint8_t byte = 0; byte < flags.size(); ++byte)
            {
                const uint8_t changed =
                    static_cast<uint8_t>(last_flags_[byte] ^ flags[byte]);
                if (changed == 0)
                    continue;

                for (uint8_t bit = 0; bit < 8; ++bit)
                {
                    const uint8_t mask = static_cast<uint8_t>(1U << bit);
                    if ((changed & mask) == 0)
                        continue;

                    DBG_LOGI(TAG,
                             "ALDL byte %u (flags[%u]) bit %u: %u -> %u",
                             static_cast<unsigned>(byte + 2U),
                             static_cast<unsigned>(byte),
                             static_cast<unsigned>(bit),
                             (last_flags_[byte] & mask) ? 1U : 0U,
                             (flags[byte] & mask) ? 1U : 0U);
                }
            }
        }

        if (rpm_state_changed)
        {
            DBG_LOGI(TAG, "RPM state changed: %d -> %d (-1=unknown, 0=zero, 1=positive)",
                     static_cast<int>(last_rpm_class_),
                     static_cast<int>(rpm_class));
        }

        last_flags_ = flags;
        last_rpm_class_ = rpm_class;
        last_log_ms_ = now_ms;
        initialized_ = true;
        return true;
    }

private:
    static constexpr const char *TAG = "DTC_CAPTURE";
    DtcRawFlags::Bytes last_flags_{};
    uint32_t last_log_ms_ = 0;
    int8_t last_rpm_class_ = -1;
    bool initialized_ = false;
    bool invalid_reported_ = false;
};
