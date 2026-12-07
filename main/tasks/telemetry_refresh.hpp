#pragma once

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "telemetry_manager.hpp"
#include "screen_manager.hpp"
#include "vehicle_analytics.hpp"

// UI presentation only. Never integrates samples or owns TripComputer.
class TelemetryRefresh final
{
public:
    TelemetryRefresh(TelemetryManager &telemetry, ScreenManager &screens, VehicleAnalytics &analytics)
        : telemetry_(telemetry), screens_(screens), analytics_(analytics) {}

    esp_err_t start();

private:
    static void task_entry(void *arg);
    void run();

    TelemetryManager &telemetry_;
    ScreenManager &screens_;
    VehicleAnalytics &analytics_;
    TaskHandle_t task_ = nullptr;
};
