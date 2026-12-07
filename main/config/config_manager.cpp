#include "config_manager.hpp"
#include "sdcard.hpp"
#include <esp_log.h>
#include <cstdio>
#include "debug_log.hpp"

ConfigManager::ConfigManager()
{
    setDefaults();
}

void ConfigManager::setDefaults()
{
    config_.magic_number = 0x43464731;
    config_.max_rpm = 7000;
    config_.warning_coolant_temp = 105.0f;
    config_.o2_rich_threshold = 0.450f;
    config_.o2_lean_threshold = 0.400f;
    
    //Set sdcard mounted
    SDCard::mounted_ = true;
}

void ConfigManager::load()
{
    if (!SDCard::getInstance().isMounted()) {
        ESP_LOGW(TAG, "SD card not mounted. Using default configuration.");
        return;
    }

    // Open in binary read mode ("rb")
    FILE *f = fopen(config_path_.c_str(), "rb");
    if (f == nullptr) {
        ESP_LOGW(TAG, "Binary config file not found. Creating one with defaults.");
        save();
        return;
    }

    AppConfig temp_config;
    size_t read_bytes = fread(&temp_config, 1, sizeof(AppConfig), f);
    fclose(f);

    // Validate that the size matches and the magic header is correct
    if (read_bytes != sizeof(AppConfig) || temp_config.magic_number != 0x43464731) {
        ESP_LOGE(TAG, "Config file is corrupted or version mismatch! Re-saving defaults.");
        setDefaults();
        save();
        return;
    }

    config_ = temp_config;
    DBG_LOGI(TAG, "Configuration loaded successfully in binary format.");
}

void ConfigManager::save()
{
    if (!SDCard::getInstance().isMounted()) {
        ESP_LOGE(TAG, "Cannot save config: SD card not mounted.");
        return;
    }

    // Open in binary write mode ("wb")
    FILE *f = fopen(config_path_.c_str(), "wb");
    if (f == nullptr) {
        ESP_LOGE(TAG, "Failed to open config file for binary writing.");
        return;
    }

    size_t written = fwrite(&config_, 1, sizeof(AppConfig), f);
    fclose(f);

    if (written != sizeof(AppConfig)) {
        ESP_LOGE(TAG, "Failed to write complete binary configuration.");
        return;
    }

    DBG_LOGI(TAG, "Configuration saved successfully in binary format.");
}