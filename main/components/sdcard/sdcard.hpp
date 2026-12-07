#pragma once

#include <string>
#include <sdmmc_cmd.h>

#define SDCARD_PIN_MISO GPIO_NUM_23
#define SDCARD_PIN_MOSI GPIO_NUM_19
#define SDCARD_PIN_SCK  GPIO_NUM_18
#define SDCARD_PIN_CS   GPIO_NUM_5

class SDCard
{
public:
    static SDCard &getInstance()
    {
        static SDCard instance;
        return instance;
    }

    bool init();
    bool deinit();
    static bool isMounted() { return mounted_; }

    std::string getMountPoint() { return mount_point_; }

    static bool mounted_;
    static bool present_;

private:
    sdmmc_card_t *card_ = nullptr;
    static constexpr const char *TAG = "SD_CARD";

    SDCard() = default;
    ~SDCard() = default;
    SDCard(const SDCard &) = delete;
    SDCard &operator=(const SDCard &) = delete;

    const std::string mount_point_ = "/sdcard";

    
};