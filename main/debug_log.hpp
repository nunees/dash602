#pragma once

#include "esp_log.h"
#include "sdkconfig.h"

// Verbose logs: menuconfig -> Corsair Vision -> Verbose logs (CONFIG_CORSAIR_DEBUG_MODE).
#if defined(CONFIG_CORSAIR_DEBUG_MODE) && CONFIG_CORSAIR_DEBUG_MODE
#define CORSAIR_DEBUG_MODE 1
#else
#define CORSAIR_DEBUG_MODE 0
#endif

// Info log printed only in debug mode. Otherwise the call is dead code and
// removed by the compiler; its arguments are still type-checked, so values
// used only for logging do not trigger unused-variable warnings.
#define DBG_LOGI(tag, format, ...)                      \
    do                                                  \
    {                                                   \
        if (CORSAIR_DEBUG_MODE)                         \
            ESP_LOGI(tag, format, ##__VA_ARGS__);       \
    } while (0)
