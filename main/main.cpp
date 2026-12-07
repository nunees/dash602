#include "esp_err.h"
#include "esp_log.h"
#include "corsair_application.hpp"
#include "debug_log.hpp"

extern "C" void app_main(void)
{
    // Verbose logs (menuconfig -> Corsair Vision) on: everything at INFO,
    // including ESP-IDF components. Off: warnings and errors only, plus the
    // dashboard MAC needed to pair the vehicle bridge.
    if (CORSAIR_DEBUG_MODE)
    {
        esp_log_level_set("*", ESP_LOG_INFO);
    }
    else
    {
        esp_log_level_set("*", ESP_LOG_WARN);
        esp_log_level_set("VEHICLE_LINK", ESP_LOG_INFO);
    }

    // Static lifetime: FreeRTOS callbacks hold references to this application.
    static CorsairApplication app;
    ESP_ERROR_CHECK(app.start());
}
