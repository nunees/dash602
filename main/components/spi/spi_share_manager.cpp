
#include "spi_share_manager.hpp"

#include "driver/gpio.h"
#include "esp_log.h"
#include "debug_log.hpp"

static constexpr const char *TAG = "SHARED_SPI_BUS";

SPIShareManager::SPIShareManager()
{
    mutex_ = xSemaphoreCreateMutex();
}

SPIShareManager::~SPIShareManager()
{
    // Shutdown must happen after clients and their
    // tasks have stopped using this manager.
    if (mutex_ != nullptr)
    {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

esp_err_t SPIShareManager::init(
    Client touch,
    Client sdcard)
{
    if (mutex_ == nullptr)
    {
        return ESP_ERR_NO_MEM;
    }

    if (configured_ || mode_ != Mode::NONE)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (!touch.start || !touch.stop ||
        !sdcard.start || !sdcard.stop)
    {
        return ESP_ERR_INVALID_ARG;
    }

    touch_ = touch;
    sdcard_ = sdcard;

    configured_ = true;

    DBG_LOGI(TAG, "Shared SPI3 manager configured");

    return ESP_OK;
}

esp_err_t SPIShareManager::initialize_bus(Mode mode)
{
    spi_bus_config_t config = {};

    if (mode == Mode::TOUCH)
    {
        config.sclk_io_num = GPIO_NUM_25;
        config.mosi_io_num = GPIO_NUM_32;
        config.miso_io_num = GPIO_NUM_39;
    }
    else if (mode == Mode::SDCARD)
    {
        config.sclk_io_num = GPIO_NUM_18;
        config.mosi_io_num = GPIO_NUM_23;
        config.miso_io_num = GPIO_NUM_19;
    }
    else
    {
        return ESP_ERR_INVALID_ARG;
    }

    config.quadwp_io_num = GPIO_NUM_NC;
    config.quadhd_io_num = GPIO_NUM_NC;
    config.max_transfer_sz = 4096;

    DBG_LOGI(
        TAG,
        "Initializing SPI3 for %s",
        mode == Mode::TOUCH ? "touch" : "SD card"
    );

    esp_err_t err = spi_bus_initialize(
        HOST,
        &config,
        SPI_DMA_CH_AUTO
    );

    if (err == ESP_OK)
    {
        bus_initialized_ = true;
    }

    return err;
}

esp_err_t SPIShareManager::release_bus()
{
    if (!bus_initialized_)
    {
        return ESP_OK;
    }

    esp_err_t err = spi_bus_free(HOST);

    if (err == ESP_OK)
    {
        bus_initialized_ = false;
    }

    return err;
}

esp_err_t SPIShareManager::switch_mode(Mode target)
{
    if (!configured_ || mutex_ == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (target == Mode::NONE)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(mutex_, portMAX_DELAY) != pdTRUE)
    {
        return ESP_FAIL;
    }

    if (mode_ == target)
    {
        xSemaphoreGive(mutex_);
        return ESP_OK;
    }

    DBG_LOGI(
        TAG,
        "Switching SPI3: %d -> %d",
        static_cast<int>(mode_),
        static_cast<int>(target)
    );

    // Stop the current client before freeing SPI3.
    if (mode_ != Mode::NONE)
    {
        Client &previous =
            mode_ == Mode::TOUCH ? touch_ : sdcard_;

        esp_err_t err = previous.stop(previous.context);

        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "Failed to stop previous client");
            xSemaphoreGive(mutex_);
            return err;
        }

        // The old client is now inactive.
        mode_ = Mode::NONE;
    }

    esp_err_t err = release_bus();

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to release SPI3");
        xSemaphoreGive(mutex_);
        return err;
    }

    // Initialize the requested physical pin mapping.
    err = initialize_bus(target);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to initialize SPI3");
        xSemaphoreGive(mutex_);
        return err;
    }

    Client &next =
        target == Mode::TOUCH ? touch_ : sdcard_;

    err = next.start(next.context);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to start requested client");

        // Client start callbacks must clean up partial
        // initialization before returning an error.
        esp_err_t cleanup = release_bus();

        if (cleanup != ESP_OK)
        {
            ESP_LOGE(TAG, "SPI3 cleanup failed");
        }

        xSemaphoreGive(mutex_);
        return err;
    }

    mode_ = target;

    DBG_LOGI(
        TAG,
        "SPI3 now assigned to %s",
        target == Mode::TOUCH ? "XPT2046" : "SD card"
    );

    xSemaphoreGive(mutex_);

    return ESP_OK;
}

esp_err_t SPIShareManager::enter_touch_mode()
{
    return switch_mode(Mode::TOUCH);
}

esp_err_t SPIShareManager::enter_sd_mode()
{
    return switch_mode(Mode::SDCARD);
}

SPIShareManager::Mode SPIShareManager::current_mode() const
{
    // Intended for diagnostics after initialization.
    // Do not use this as a synchronization primitive.
    return mode_;
}
