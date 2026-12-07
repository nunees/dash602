
#include "lvgl_manager.hpp"

#include "esp_lcd_touch.h"
#include "esp_lcd_touch_xpt2046.h"

#include "esp_log.h"
#include "esp_check.h"
#include "esp_err.h"

#include "lvgl.h"
#include "esp_lcd_panel_io.h"
#include "esp_lvgl_port.h"
#include "esp_lvgl_port_disp.h"

#include "display.hpp"
#include "debug_log.hpp"

#define TOUCH_SPI_HOST SPI3_HOST

#define TOUCH_PIN_SCLK GPIO_NUM_25
#define TOUCH_PIN_MOSI GPIO_NUM_32
#define TOUCH_PIN_MISO GPIO_NUM_39
#define TOUCH_PIN_CS   GPIO_NUM_33
#define TOUCH_PIN_IRQ  GPIO_NUM_36

LVGLDisplay::LVGLDisplay(
    Display &display,
    int width,
    int height,
    int buffer_rows
)
    : display_(display),
      width_(width),
      height_(height),
      buffer_rows_(buffer_rows),
      m_disp_handle(nullptr)
{
}

// =========================================================
// Touch test callback
// =========================================================

void LVGLDisplay::touch_test_callback(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_PRESSED)
    {
        DBG_LOGI(
            "TOUCH_TEST",
            "Touch button pressed successfully!"
        );
    }
}

// =========================================================
// Initialize LVGL and display only
// SPI3 is NOT initialized here.
// =========================================================

esp_err_t LVGLDisplay::init()
{
    DBG_LOGI(
        TAG,
        "Initializing LVGL display subsystem (%dx%d)...",
        width_,
        height_
    );

    const lvgl_port_cfg_t lvgl_config =
        ESP_LVGL_PORT_INIT_CONFIG();

    ESP_RETURN_ON_ERROR(
        lvgl_port_init(&lvgl_config),
        TAG,
        "LVGL initialization failed"
    );

    // =====================================================
    // Display configuration
    // =====================================================

    lvgl_port_display_cfg_t display_config = {};

    display_config.io_handle = display_.get_io();
    display_config.panel_handle = display_.get_panel();

    display_config.buffer_size = width_ * buffer_rows_;
    display_config.double_buffer = true;

    display_config.hres = width_;
    display_config.vres = height_;

    display_config.monochrome = false;

    // Preserve existing display rotation
    display_config.rotation.swap_xy = true;
    display_config.rotation.mirror_x = true;
    display_config.rotation.mirror_y = false;

    display_config.flags.buff_dma = true;
    display_config.flags.swap_bytes = true;

    m_disp_handle = lvgl_port_add_disp(&display_config);

    if (m_disp_handle == nullptr)
    {
        ESP_LOGE(
            TAG,
            "Failed to register LVGL display"
        );

        return ESP_FAIL;
    }

    DBG_LOGI(
        TAG,
        "LVGL display registered successfully"
    );

    // Touch initialization is intentionally omitted.
    // SharedSpiManager will call start_touch()
    // after configuring SPI3 for the XPT2046.

    DBG_LOGI(
        TAG,
        "LVGL display initialized; touch managed externally"
    );

    return ESP_OK;
}

// =========================================================
// Initialize XPT2046 hardware
// SPI3 must ALREADY be initialized by SharedSpiManager.
// =========================================================

esp_err_t LVGLDisplay::init_touch()
{
    DBG_LOGI(
        TAG,
        "Initializing XPT2046 touchscreen (CYD)..."
    );

    if (m_disp_handle == nullptr)
    {
        ESP_LOGE(
            TAG,
            "Cannot initialize touch before LVGL display"
        );

        return ESP_ERR_INVALID_STATE;
    }

    if (touch_handle_ != nullptr ||
        touch_io_handle_ != nullptr)
    {
        ESP_LOGE(
            TAG,
            "Touchscreen resources already allocated"
        );

        return ESP_ERR_INVALID_STATE;
    }

    // =====================================================
    // 1. Configure XPT2046 SPI panel IO
    // =====================================================

    esp_lcd_panel_io_spi_config_t tp_io_config = {};

    tp_io_config.cs_gpio_num = TOUCH_PIN_CS;
    tp_io_config.dc_gpio_num = GPIO_NUM_NC;

    tp_io_config.spi_mode = 0;
    tp_io_config.pclk_hz = 2 * 1000 * 1000;

    tp_io_config.trans_queue_depth = 3;

    tp_io_config.lcd_cmd_bits = 8;
    tp_io_config.lcd_param_bits = 8;

    esp_err_t err = esp_lcd_new_panel_io_spi(
        (esp_lcd_spi_bus_handle_t)TOUCH_SPI_HOST,
        &tp_io_config,
        &touch_io_handle_
    );

    if (err != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Failed to create XPT2046 SPI IO: %s",
            esp_err_to_name(err)
        );

        touch_io_handle_ = nullptr;

        return err;
    }

    DBG_LOGI(
        TAG,
        "XPT2046 SPI interface created"
    );

    // =====================================================
    // 2. Configure XPT2046 touchscreen
    // =====================================================

    esp_lcd_touch_config_t tp_cfg = {};

    // The XPT2046 driver scales raw ADC values to x_max/y_max BEFORE
    // applying swap_xy. With swap_xy enabled for landscape, x_max/y_max must
    // describe the panel's native (portrait) axes: 240 x 320. Using 320 x 240
    // here limits reported X to 0..240 and stretches Y to 0..320, so the
    // bottom row and the right side of the screen can never be touched.
    tp_cfg.x_max = static_cast<uint16_t>(height_); // 240 before swap
    tp_cfg.y_max = static_cast<uint16_t>(width_);  // 320 before swap

    tp_cfg.rst_gpio_num = GPIO_NUM_NC;
    tp_cfg.int_gpio_num = TOUCH_PIN_IRQ;

    // Preserve existing touch coordinate configuration
    tp_cfg.flags.swap_xy = true;
    tp_cfg.flags.mirror_x = false;
    tp_cfg.flags.mirror_y = false;

    // =====================================================
    // 3. Initialize XPT2046 driver
    // =====================================================

    err = esp_lcd_touch_new_spi_xpt2046(
        touch_io_handle_,
        &tp_cfg,
        &touch_handle_
    );

    if (err != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "XPT2046 driver initialization failed: %s",
            esp_err_to_name(err)
        );

        touch_handle_ = nullptr;

        esp_lcd_panel_io_del(touch_io_handle_);
        touch_io_handle_ = nullptr;

        // Do not free SPI3 here.
        // SharedSpiManager owns the bus.

        return err;
    }

    DBG_LOGI(
        TAG,
        "XPT2046 initialized successfully"
    );

    DBG_LOGI(
        TAG,
        "Touch configuration: %dx%d, SPI3, IRQ GPIO36",
        width_,
        height_
    );

    return ESP_OK;
}

// =========================================================
// Activate touchscreen
// Called by SharedSpiManager after initializing SPI3.
// =========================================================

esp_err_t LVGLDisplay::start_touch()
{
    if (touch_indev_ != nullptr)
    {
        DBG_LOGI(
            TAG,
            "Touchscreen already active"
        );

        return ESP_OK;
    }

    if (m_disp_handle == nullptr)
    {
        ESP_LOGE(
            TAG,
            "LVGL display not initialized"
        );

        return ESP_ERR_INVALID_STATE;
    }

    DBG_LOGI(
        TAG,
        "Activating XPT2046 touchscreen..."
    );

    esp_err_t err = init_touch();

    if (err != ESP_OK)
    {
        return err;
    }

    // =====================================================
    // Configure LVGL input device
    // =====================================================

    lvgl_port_touch_cfg_t config = {};

    config.disp = m_disp_handle;
    config.handle = touch_handle_;

    config.scale.x = 1.0f;
    config.scale.y = 1.0f;

    // =====================================================
    // Register touchscreen with LVGL
    // =====================================================

    if (!lvgl_port_lock(1000))
    {
        ESP_LOGE(
            TAG,
            "Timeout acquiring LVGL lock"
        );

        esp_lcd_touch_del(touch_handle_);
        touch_handle_ = nullptr;

        esp_lcd_panel_io_del(touch_io_handle_);
        touch_io_handle_ = nullptr;

        return ESP_ERR_TIMEOUT;
    }

    touch_indev_ = lvgl_port_add_touch(&config);

    lvgl_port_unlock();

    if (touch_indev_ == nullptr)
    {
        ESP_LOGE(
            TAG,
            "Failed to register touchscreen with LVGL"
        );

        esp_lcd_touch_del(touch_handle_);
        touch_handle_ = nullptr;

        esp_lcd_panel_io_del(touch_io_handle_);
        touch_io_handle_ = nullptr;

        return ESP_FAIL;
    }

    DBG_LOGI(
        TAG,
        "XPT2046 touchscreen activated successfully"
    );

    return ESP_OK;
}

// =========================================================
// Deactivate touchscreen
// Called before SharedSpiManager releases SPI3.
// =========================================================

esp_err_t LVGLDisplay::stop_touch()
{
    DBG_LOGI(
        TAG,
        "Deactivating XPT2046 touchscreen..."
    );

    // =====================================================
    // 1. Lock LVGL before removing input device
    // =====================================================

    if (!lvgl_port_lock(1000))
    {
        ESP_LOGE(
            TAG,
            "Timeout acquiring LVGL lock"
        );

        return ESP_ERR_TIMEOUT;
    }

    // =====================================================
    // 2. Remove LVGL touchscreen registration
    // =====================================================

    if (touch_indev_ != nullptr)
    {
        lvgl_port_remove_touch(touch_indev_);
        touch_indev_ = nullptr;
    }

    // =====================================================
    // 3. Release XPT2046 driver
    // =====================================================

    if (touch_handle_ != nullptr)
    {
        esp_lcd_touch_del(touch_handle_);
        touch_handle_ = nullptr;
    }

    // =====================================================
    // 4. Release SPI panel IO
    // =====================================================

    if (touch_io_handle_ != nullptr)
    {
        esp_lcd_panel_io_del(touch_io_handle_);
        touch_io_handle_ = nullptr;
    }

    lvgl_port_unlock();

    // SPI3 remains allocated here.
    // SharedSpiManager will call spi_bus_free().

    DBG_LOGI(
        TAG,
        "XPT2046 touchscreen deactivated successfully"
    );

    return ESP_OK;
}



// #include "lvgl_manager.hpp"

// #include "esp_lcd_touch.h"
// #include "esp_lcd_touch_xpt2046.h"

// #include "esp_log.h"
// #include "esp_check.h"
// #include "esp_err.h"

// #include "lvgl.h"
// #include "esp_lcd_panel_io.h"
// #include "esp_lvgl_port.h"
// #include "esp_lvgl_port_disp.h"

// #include "display.hpp"

// #define TOUCH_SPI_HOST SPI3_HOST

// #define TOUCH_PIN_SCLK GPIO_NUM_25
// #define TOUCH_PIN_MOSI GPIO_NUM_32
// #define TOUCH_PIN_MISO GPIO_NUM_39
// #define TOUCH_PIN_CS   GPIO_NUM_33
// #define TOUCH_PIN_IRQ  GPIO_NUM_36

// LVGLDisplay::LVGLDisplay(Display &display, int width, int height, int buffer_rows)
//     : display_(display), width_(width), height_(height), buffer_rows_(buffer_rows), m_disp_handle(nullptr)
// {
// }

// // =========================================================
// // Touch test callback
// // =========================================================

// void LVGLDisplay::touch_test_callback(lv_event_t *event)
// {
//     if (lv_event_get_code(event) == LV_EVENT_PRESSED)
//     {
//         ESP_LOGI("TOUCH_TEST", "Touch button pressed successfully!");
//     }
// }

// // =========================================================
// // Initialize LVGL
// // =========================================================

// esp_err_t LVGLDisplay::init()
// {
//     ESP_LOGI(TAG, "Initializing LVGL display subsystem (%dx%d)...", width_, height_);

//     // Initialize LVGL and background task
//     const lvgl_port_cfg_t lvgl_config = ESP_LVGL_PORT_INIT_CONFIG();

//     ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_config), TAG, "LVGL initialization failed");

//     // =====================================================
//     // Display configuration
//     // =====================================================

//     lvgl_port_display_cfg_t display_config = { };

//     display_config.io_handle = display_.get_io();
//     display_config.panel_handle = display_.get_panel();

//     display_config.buffer_size = width_ * buffer_rows_;
//     display_config.double_buffer = true;

//     display_config.hres = width_;
//     display_config.vres = height_;

//     display_config.monochrome = false;

//     display_config.rotation.swap_xy = true;
//     display_config.rotation.mirror_x = true;
//     display_config.rotation.mirror_y = false;

//     display_config.flags.buff_dma = true;
//     display_config.flags.swap_bytes = true;

//     m_disp_handle = lvgl_port_add_disp(&display_config);

//     if (m_disp_handle == nullptr)
//     {
//         ESP_LOGE(TAG, "Failed to register LVGL display");
//         return ESP_FAIL;
//     }

//     ESP_LOGI(TAG, "LVGL display registered successfully");

//     // =====================================================
//     // Initialize XPT2046
//     // =====================================================

//     esp_err_t err = init_touch();

//     if (err != ESP_OK)
//     {
//         ESP_LOGE(TAG, "Touch initialization failed: %s", esp_err_to_name(err));

//         return err;
//     }

//     // Validate touch handle before LVGL registration
//     if (touch_handle_ == nullptr)
//     {
//         ESP_LOGE(TAG, "Touch handle is NULL");
//         return ESP_ERR_INVALID_STATE;
//     }

//     // =====================================================
//     // Register touch input with LVGL
//     // =====================================================

//     lvgl_port_touch_cfg_t touch_config = { };

//     touch_config.disp = m_disp_handle;
//     touch_config.handle = touch_handle_;

//     touch_config.scale.x = 1.0f;
//     touch_config.scale.y = 1.0f;

//     touch_indev_ = lvgl_port_add_touch(&touch_config);

//     if (touch_indev_ == nullptr)
//     {
//         ESP_LOGE(TAG, "Failed to register touch input with LVGL");

//         return ESP_FAIL;
//     }

//     ESP_LOGI(TAG, "LVGL touch registered successfully");

//     ESP_LOGI(TAG, "LVGL display and XPT2046 initialized successfully");

//     return ESP_OK;
// }

// // =========================================================
// // Initialize XPT2046 hardware
// // =========================================================
// esp_err_t LVGLDisplay::init_touch()
// {
//     ESP_LOGI(TAG, "Initializing XPT2046 touchscreen (CYD)...");

//     // =====================================================
//     // 1. Initialize dedicated SPI3 bus
//     // =====================================================

//     spi_bus_config_t buscfg = {};

//     buscfg.sclk_io_num = TOUCH_PIN_SCLK;
//     buscfg.mosi_io_num = TOUCH_PIN_MOSI;
//     buscfg.miso_io_num = TOUCH_PIN_MISO;

//     buscfg.quadwp_io_num = GPIO_NUM_NC;
//     buscfg.quadhd_io_num = GPIO_NUM_NC;

//     buscfg.max_transfer_sz = 4096;

//     esp_err_t err = spi_bus_initialize(
//         TOUCH_SPI_HOST,
//         &buscfg,
//         SPI_DMA_CH_AUTO
//     );

//     if (err != ESP_OK)
//     {
//         ESP_LOGE(
//             TAG,
//             "Touch SPI bus initialization failed: %s",
//             esp_err_to_name(err)
//         );

//         return err;
//     }

//     ESP_LOGI(TAG, "Touch SPI3 bus initialized");

//     // =====================================================
//     // 2. Configure XPT2046 SPI panel IO
//     // =====================================================

//     esp_lcd_panel_io_spi_config_t tp_io_config = {};

//     tp_io_config.cs_gpio_num = TOUCH_PIN_CS;
//     tp_io_config.dc_gpio_num = GPIO_NUM_NC;

//     tp_io_config.spi_mode = 0;
//     tp_io_config.pclk_hz = 2 * 1000 * 1000;

//     tp_io_config.trans_queue_depth = 3;

//     tp_io_config.lcd_cmd_bits = 8;
//     tp_io_config.lcd_param_bits = 8;

//     err = esp_lcd_new_panel_io_spi(
//         (esp_lcd_spi_bus_handle_t)TOUCH_SPI_HOST,
//         &tp_io_config,
//         &touch_io_handle_
//     );

//     if (err != ESP_OK)
//     {
//         ESP_LOGE(
//             TAG,
//             "Failed to create XPT2046 SPI IO: %s",
//             esp_err_to_name(err)
//         );

//         spi_bus_free(TOUCH_SPI_HOST);
//         return err;
//     }

//     ESP_LOGI(TAG, "XPT2046 SPI interface created");

//     // =====================================================
//     // 3. Configure XPT2046 touchscreen
//     // =====================================================

//     esp_lcd_touch_config_t tp_cfg = {};

//     // Landscape resolution
//     tp_cfg.x_max = static_cast<uint16_t>(width_);
//     tp_cfg.y_max = static_cast<uint16_t>(height_);

//     // XPT2046 has no dedicated reset pin
//     tp_cfg.rst_gpio_num = GPIO_NUM_NC;

//     // CYD touch interrupt
//     tp_cfg.int_gpio_num = TOUCH_PIN_IRQ;

//     // Coordinate transformation
//     tp_cfg.flags.swap_xy = false;
//     tp_cfg.flags.mirror_x = false;
//     tp_cfg.flags.mirror_y = false;

//     // =====================================================
//     // 4. Initialize XPT2046 driver
//     // =====================================================

//     err = esp_lcd_touch_new_spi_xpt2046(
//         touch_io_handle_,
//         &tp_cfg,
//         &touch_handle_
//     );

//     if (err != ESP_OK)
//     {
//         ESP_LOGE(
//             TAG,
//             "XPT2046 driver initialization failed: %s",
//             esp_err_to_name(err)
//         );

//         esp_lcd_panel_io_del(touch_io_handle_);
//         touch_io_handle_ = nullptr;

//         spi_bus_free(TOUCH_SPI_HOST);

//         return err;
//     }

//     ESP_LOGI(
//         TAG,
//         "XPT2046 initialized successfully"
//     );

//     ESP_LOGI(
//         TAG,
//         "Touch configuration: %dx%d, SPI3, IRQ GPIO36",
//         width_,
//         height_
//     );

//     return ESP_OK;
// }


// esp_err_t LVGLDisplay::start_touch()
// {
//     if (touch_indev_ != nullptr)
//     {
//         return ESP_OK;
//     }

//     // init_touch() now creates only the XPT2046
//     // panel IO and driver, not the SPI3 bus.
//     esp_err_t err = init_touch();

//     if (err != ESP_OK)
//     {
//         return err;
//     }

//     lvgl_port_touch_cfg_t config = {};

//     config.disp = m_disp_handle;
//     config.handle = touch_handle_;
//     config.scale.x = 1.0f;
//     config.scale.y = 1.0f;

//     if (!lvgl_port_lock(1000))
//     {
//         esp_lcd_touch_del(touch_handle_);
//         touch_handle_ = nullptr;

//         esp_lcd_panel_io_del(touch_io_handle_);
//         touch_io_handle_ = nullptr;

//         return ESP_ERR_TIMEOUT;
//     }

//     touch_indev_ = lvgl_port_add_touch(&config);

//     lvgl_port_unlock();

//     if (touch_indev_ == nullptr)
//     {
//         esp_lcd_touch_del(touch_handle_);
//         touch_handle_ = nullptr;

//         esp_lcd_panel_io_del(touch_io_handle_);
//         touch_io_handle_ = nullptr;

//         return ESP_FAIL;
//     }

//     ESP_LOGI(TAG, "XPT2046 touchscreen activated");

//     return ESP_OK;
// }

// esp_err_t LVGLDisplay::stop_touch()
// {
//     if (!lvgl_port_lock(1000))
//     {
//         return ESP_ERR_TIMEOUT;
//     }

//     // Remove LVGL input registration first.
//     // This prevents further polling of the driver.
//     if (touch_indev_ != nullptr)
//     {
//         lvgl_port_remove_touch(touch_indev_);
//         touch_indev_ = nullptr;
//     }

//     // No LVGL touch polling can occur after this point.
//     if (touch_handle_ != nullptr)
//     {
//         esp_lcd_touch_del(touch_handle_);
//         touch_handle_ = nullptr;
//     }

//     if (touch_io_handle_ != nullptr)
//     {
//         esp_lcd_panel_io_del(touch_io_handle_);
//         touch_io_handle_ = nullptr;
//     }

//     lvgl_port_unlock();

//     ESP_LOGI(TAG, "XPT2046 touchscreen deactivated");

//     return ESP_OK;
// }
