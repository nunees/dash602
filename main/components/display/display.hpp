#ifndef DEBUG_H_
#define DEBUG_H_

#include "esp_err.h"
#include "esp_lcd_types.h"
class Display
{
public:
    static constexpr int backlight_pin() { return LCD_PIN_BL; }
    // CYD ambient-light sensor (LDR), input-only pin on ADC1 channel 6.
    static constexpr int LDR_PIN = 34;
    Display() = default;
    Display(const Display &) = delete;
    Display &operator=(const Display &) = delete;

    esp_err_t init();

    // LCD Handles
    esp_lcd_panel_io_handle_t get_io() const;
    esp_lcd_panel_handle_t get_panel() const;

private:
    static constexpr const char *TAG = "DISPLAY";

    // Display Resolution
    static constexpr int LCD_HRES = 240;
    static constexpr int LCD_VRES = 320;

    // GPIO configuration
    static constexpr int LCD_PIN_MOSI = 13;
    static constexpr int LCD_PIN_SCLK = 14;
    static constexpr int LCD_PIN_MISO = 12;
    static constexpr int LCD_PIN_CS = 15;
    static constexpr int LCD_PIN_DC = 2;
    static constexpr int LCD_PIN_RST = -1;
    static constexpr int LCD_PIN_BL = 21;

    // Hardware handles
    esp_lcd_panel_io_handle_t lcd_io_ = nullptr;
    esp_lcd_panel_handle_t lcd_panel_ = nullptr;

    bool initialized_ = false;
};

#endif // !DEBUG_H_
