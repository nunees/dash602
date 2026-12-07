#pragma once

#include "lvgl.h"
#include "theme.hpp"

// What the header icons show. Unknown = icon greyed out.
struct VehicleStatus
{
    bool online = false;          // fresh ECU telemetry
    bool fan_known = false;
    bool fan_on = false;
    bool fuel_pump_known = false;
    bool fuel_pump_on = false;
    bool faults_known = false;
    bool faults_present = false;
    bool alarm_active = false;    // an engine alarm is active (acknowledged or not)
    // Datalogger: REC icon.
    bool recording = false;
    bool log_on_flash = false;    // exporting the recording to the SD card
    bool log_error = false;       // last burst could not be stored
};

// Status icons at the top-left of every page: radiator fan (spins while on),
// fuel pump, check-engine / alarm and datalogger REC (tap = log marker).
// Lives on lv_layer_top(), so one instance is drawn over whichever screen
// is loaded. LVGL lock required for all calls.
class HeaderStatus
{
public:
    using MarkerCallback = void (*)(void *context);

    static constexpr lv_coord_t X = 9;
    static constexpr lv_coord_t Y = 3;

    void create(const Theme &theme);
    void update(const VehicleStatus &status, const Theme &theme);
    void set_marker_callback(MarkerCallback callback, void *context);

private:
    lv_obj_t *root_ = nullptr;
    lv_obj_t *fan_ = nullptr;
    lv_obj_t *pump_ = nullptr;
    lv_obj_t *fault_ = nullptr;
    lv_obj_t *rec_ = nullptr;
    MarkerCallback marker_callback_ = nullptr;
    void *marker_context_ = nullptr;

    bool has_state_ = false;
    bool fan_spinning_ = false;
    VehicleStatus last_ { };
    uint32_t last_theme_bg_ = 0;

    void set_fan_spin(bool spin);
    static void on_rec_clicked(lv_event_t *event);
};
