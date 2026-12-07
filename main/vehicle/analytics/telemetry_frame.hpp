#pragma once

#include <cstdint>

#include "datalink.hpp"
#include "ecu_decoder.hpp"

// One accepted, decoded ECU frame as seen by the analytics pipeline.
struct TelemetryFrame
{
    int64_t time_us = 0;                // esp_timer_get_time() on arrival
    Datalink::EcuTelemetryData raw { }; // untouched transport payload
    EcuMeasurements m { };              // EcuDecoder output
    float fuel_lph = 0.0f;              // NaN while fuel is not calibrated
};

// Receives every decoded frame, on the TelemetryManager task.
// Implementations must be quick and must not touch LVGL.
class FrameObserver
{
public:
    virtual ~FrameObserver() = default;
    virtual void on_frame(const TelemetryFrame &frame) = 0;
};
