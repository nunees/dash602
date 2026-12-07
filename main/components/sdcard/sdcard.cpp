
#include "sdcard.hpp"

#include <esp_log.h>
#include <esp_err.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>

#include <driver/sdspi_host.h>
#include <driver/spi_master.h>
#include <driver/gpio.h>
#include "debug_log.hpp"

bool SDCard::mounted_ = false;
bool SDCard::present_ = false;

bool SDCard::init()
{
    if (mounted_)
    {
        DBG_LOGI(TAG, "SD card already mounted");
        return true;
    }

    // =====================================================
    // 1. FAT filesystem
    // =====================================================

    esp_vfs_fat_sdmmc_mount_config_t mount_config = { };

    mount_config.format_if_mount_failed = false;
    mount_config.max_files = 5;
    mount_config.allocation_unit_size = 16 * 1024;

    // =====================================================
    // 2. Reuse SPI2 initialized by Display::init()
    // =====================================================

    static constexpr spi_host_device_t SD_SPI_HOST = SPI3_HOST;

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI3_HOST;
    host.max_freq_khz = 800000;

    // =====================================================
    // 3. SD card SPI device
    // =====================================================

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.host_id = SD_SPI_HOST;
    slot_config.gpio_cs = GPIO_NUM_5;

    DBG_LOGI(TAG, "Mounting SD card on shared SPI3 (CS=%d)", SDCARD_PIN_CS);

    // =====================================================
    // 4. Mount filesystem
    // =====================================================

    esp_err_t ret = esp_vfs_fat_sdspi_mount(mount_point_.c_str(), &host, &slot_config, &mount_config, &card_);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "SD card mount failed: %s", esp_err_to_name(ret));

        return false;
    }

    mounted_ = true;
    present_ = true;

    DBG_LOGI(TAG, "SD card mounted successfully at %s", mount_point_.c_str());

    sdmmc_card_print_info(stdout, card_);

    return true;
}

bool SDCard::deinit()
{
    if (!mounted_)
    {
        return true;
    }

    // Keep a pointer to the mounted card in the
    // SDCard instance, not as a local init() variable.
    esp_err_t err = esp_vfs_fat_sdcard_unmount(mount_point_.c_str(), card_);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "SD card unmount failed: %s", esp_err_to_name(err));

        return false;
    }

    card_ = nullptr;
    mounted_ = false;

    DBG_LOGI(TAG, "SD card unmounted");

    return true;
}
