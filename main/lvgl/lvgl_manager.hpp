#pragma once

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "lvgl.h"

#include "display.hpp"

class LVGLDisplay
{
public:
    // Constructor allows passing custom resolutions and buffer rows if reused on different panels
    explicit LVGLDisplay(Display &display, int width = 320, int height = 240, int buffer_rows = 40);
    ~LVGLDisplay() = default;

    esp_err_t init();
    lv_disp_t *get_display_handle() const;
    lv_indev_t *get_touch_indev() const { return touch_indev_; }

    esp_err_t init_touch();
    esp_err_t start_touch();
    esp_err_t stop_touch();

    esp_lcd_touch_handle_t get_touch_handle() { return touch_handle_; }

    static void touch_test_callback(lv_event_t *event);

private:
    static constexpr const char *TAG = "LVGLDisplay";

    Display &display_;

    int width_;
    int height_;
    int buffer_rows_;

    lv_disp_t *m_disp_handle = nullptr;

    static constexpr gpio_num_t TOUCH_PIN_SCLK = GPIO_NUM_25;
    static constexpr gpio_num_t TOUCH_PIN_MOSI = GPIO_NUM_32;
    static constexpr gpio_num_t TOUCH_PIN_MISO = GPIO_NUM_39;
    static constexpr gpio_num_t TOUCH_PIN_CS = GPIO_NUM_33;

    // Touch controller
    // esp_lcd_panel_io_handle_t touch_io_handle_ = nullptr;
    // esp_lcd_touch_handle_t touch_handle_ = nullptr;
    // lv_indev_t *touch_indev_ = nullptr;

    esp_lcd_touch_handle_t touch_handle_ = nullptr;
    esp_lcd_panel_io_handle_t touch_io_handle_ = nullptr;
    lv_indev_t *touch_indev_ = nullptr;
};
