#pragma once

#include <cstdint>

#include "lvgl.h"
#include "fuel_tank.hpp"
#include "number_pad.hpp"
#include "theme.hpp"

// "ABASTECIMENTO" panel over the Fuel page: litres pumped (keypad), full or
// partial fill, then a result view (tank level, real km/l, calibration).
// Full-screen, clickable without EVENT_BUBBLE: swipes on it never change
// the page. LVGL lock required for all calls.
class RefuelPanel
{
public:
    // Records the refuel (and applies any new calibration); runs in the LVGL task.
    using SubmitCallback = FuelTank::RefuelOutcome (*)(float liters, bool full, void *context);

    void open(lv_obj_t *screen, const Theme &theme, const FuelTank::Snapshot &tank,
              SubmitCallback on_submit, void *context);
    void close();
    // The page was deleted with the panel on it: drop the pointers only.
    void forget();
    bool is_open() const { return root_ != nullptr; }

private:
    lv_obj_t *screen_ = nullptr;
    lv_obj_t *root_ = nullptr;
    lv_obj_t *liters_label_ = nullptr;
    lv_obj_t *full_button_ = nullptr;
    lv_obj_t *partial_button_ = nullptr;
    lv_obj_t *info_label_ = nullptr;
    lv_obj_t *error_label_ = nullptr;
    Theme theme_ { };
    FuelTank::Snapshot tank_ { };
    SubmitCallback on_submit_ = nullptr;
    void *context_ = nullptr;
    float liters_ = 0.0f;   // 0 = not entered yet
    bool full_ = true;
    NumberPad pad_;

    void build_form();
    void render_form();
    void show_result(const FuelTank::RefuelOutcome &outcome);

    static bool on_liters_entered(double value, void *context);
    static void on_liters(lv_event_t *event);
    static void on_full(lv_event_t *event);
    static void on_partial(lv_event_t *event);
    static void on_save(lv_event_t *event);
    static void on_close(lv_event_t *event);
};
