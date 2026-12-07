#include "i2c_probe.hpp"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

static constexpr const char *TAG = "I2C_PROBE";

namespace I2cProbe
{
namespace {
constexpr int PROBE_TIMEOUT_MS = 20;
constexpr uint16_t FIRST_ADDRESS = 0x08;
constexpr uint16_t LAST_ADDRESS = 0x77;

// Idle I2C lines sit high. An unconnected pin also reads high (internal
// pull-up), and then every address simply NACKs in microseconds. A line held
// LOW (shorted, or a stuck device) would make each probe time out instead,
// so that case skips the scan.
bool line_high(int pin)
{
    gpio_config_t io { };
    io.pin_bit_mask = 1ULL << pin;
    io.mode = GPIO_MODE_INPUT;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    io.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&io) != ESP_OK)
        return false;
    esp_rom_delay_us(50); // let the weak internal pull-up charge the line
    const bool high = gpio_get_level(static_cast<gpio_num_t>(pin)) == 1;
    gpio_reset_pin(static_cast<gpio_num_t>(pin));
    return high;
}

// Scans one wiring; returns how many addresses answered.
std::size_t scan_wiring(int sda, int scl, Result &out)
{
    i2c_master_bus_config_t config { };
    config.i2c_port = -1;
    config.sda_io_num = static_cast<gpio_num_t>(sda);
    config.scl_io_num = static_cast<gpio_num_t>(scl);
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = 1;

    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_new_master_bus(&config, &bus) != ESP_OK)
        return 0;

    std::size_t found = 0;
    for (uint16_t address = FIRST_ADDRESS; address <= LAST_ADDRESS; ++address)
    {
        const esp_err_t err = i2c_master_probe(bus, address, PROBE_TIMEOUT_MS);
        if (err == ESP_ERR_TIMEOUT)
        {
            // Bus stuck or no pull-ups: stop rather than wait on every address.
            ESP_LOGW(TAG, "SDA=%d SCL=%d: bus timeout at 0x%02X, scan stopped", sda, scl, address);
            break;
        }
        if (err != ESP_OK)
            continue;
        ++found;
        if (out.count < MAX_FOUND)
            out.addresses[out.count++] = static_cast<uint8_t>(address);
        if (address >= 0x50 && address <= 0x57)
            out.eeprom = true;
    }
    i2c_del_master_bus(bus);
    gpio_reset_pin(static_cast<gpio_num_t>(sda));
    gpio_reset_pin(static_cast<gpio_num_t>(scl));
    return found;
}
} // namespace

Result scan()
{
    Result result;
    result.lines_high = line_high(PIN_A) && line_high(PIN_B);
    if (!result.lines_high)
    {
        ESP_LOGW(TAG, "CN1 (GPIO%d/GPIO%d): a line is held low, scan skipped (check the wiring)", PIN_A, PIN_B);
        return result;
    }
    result.scanned = true;

    // Usual CYD wiring first (SDA 27, SCL 22), then the other way round.
    const int wirings[2][2] = { { PIN_B, PIN_A }, { PIN_A, PIN_B } };
    for (const auto &w : wirings)
    {
        if (scan_wiring(w[0], w[1], result) == 0)
            continue;
        result.sda = w[0];
        result.scl = w[1];
        break;
    }

    if (result.count == 0)
    {
        ESP_LOGW(TAG, "CN1 (GPIO%d/GPIO%d): no I2C device answered", PIN_A, PIN_B);
        return result;
    }
    for (std::size_t i = 0; i < result.count; ++i)
        ESP_LOGW(TAG, "Found I2C device at 0x%02X (SDA=GPIO%d, SCL=GPIO%d)%s", result.addresses[i], result.sda,
                 result.scl, result.addresses[i] >= 0x50 && result.addresses[i] <= 0x57 ? "  <- 24Cxx EEPROM range" : "");
    return result;
}
} // namespace I2cProbe
