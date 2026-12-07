#ifndef CONFIG_MANAGER_HPP
#define CONFIG_MANAGER_HPP

#include <cstdint>
#include <string>

// Packed or standard struct layout for binary storage
struct AppConfig {
    uint32_t magic_number = 0x43464731; // "CFG1" identifier for integrity checks
    uint16_t max_rpm;
    float warning_coolant_temp;
    float o2_rich_threshold;
    float o2_lean_threshold;
};

class ConfigManager {
public:
    static ConfigManager& getInstance() {
        static ConfigManager instance;
        return instance;
    }

    void load();
    void save();
    
    AppConfig& getConfig() { return config_; }
    void setDefaults();

private:
    ConfigManager();
    ~ConfigManager() = default;

    static constexpr const char* TAG = "CONFIG_MANAGER";

    AppConfig config_;
    const std::string config_path_ = "/sdcard/config.bin"; // Changed extension to .bin
};

#endif // CONFIG_MANAGER_HPP