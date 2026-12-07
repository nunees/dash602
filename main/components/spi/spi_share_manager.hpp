
/**
 * @file spi_share_manager.hpp
 * @brief Shared SPI bus management for the CYD touchscreen and SD card.
 *
 * @details
 * This component was created to resolve a hardware SPI resource conflict
 * on the ESP32-2432S028R (Cheap Yellow Display).
 *
 * The board contains three SPI peripherals:
 *
 *   1. TFT LCD display
 *      - SPI host : SPI2_HOST
 *      - SCLK     : GPIO14
 *      - MOSI     : GPIO13
 *      - MISO     : GPIO12
 *      - CS       : GPIO15
 *
 *   2. XPT2046 resistive touchscreen
 *      - SPI host : SPI3_HOST
 *      - SCLK     : GPIO25
 *      - MOSI     : GPIO32
 *      - MISO     : GPIO39
 *      - CS       : GPIO33
 *
 *   3. Built-in microSD card reader
 *      - SPI host : SPI3_HOST
 *      - SCLK     : GPIO18
 *      - MOSI     : GPIO23
 *      - MISO     : GPIO19
 *      - CS       : GPIO5
 *
 * The ESP32 provides only two general-purpose hardware SPI controllers,
 * SPI2 and SPI3. Since the touchscreen and SD card use different GPIO
 * connections, they cannot operate simultaneously on SPI3 with their
 * existing pin configurations.
 *
 * This manager solves the conflict through exclusive, sequential access
 * to SPI3_HOST.
 *
 * When switching between peripherals, it:
 *
 *   1. Stops the currently active peripheral.
 *   2. Releases the existing SPI bus configuration.
 *   3. Initializes SPI3 using the target peripheral's GPIO mapping.
 *   4. Starts the requested peripheral.
 *
 * The TFT display remains independently connected to SPI2_HOST and
 * continues operating during these transitions.
 *
 * @note
 * This component is designed for ESP-IDF and FreeRTOS.
 *
 * @warning
 * Peripheral drivers must not initialize or free SPI3 themselves.
 * SPI3 ownership belongs exclusively to SPIShareManager.
 *
 * @warning
 * All active transactions must finish before switching modes.
 * SD files must be closed before unmounting, and LVGL touchscreen
 * polling must be stopped before releasing the touch driver.
 */

#pragma once

#include <cstdint>

#include "esp_err.h"
#include "driver/spi_master.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/**
 * @class SPIShareManager
 * @brief Coordinates exclusive access to the ESP32 SPI3 controller.
 *
 * @details
 * SPIShareManager manages the lifecycle of the SPI3 bus and switches
 * its GPIO configuration between the XPT2046 touchscreen and the
 * built-in microSD card reader.
 *
 * Each peripheral is represented by a Client structure containing
 * initialization and shutdown callbacks.
 *
 * The manager invokes these callbacks during mode transitions,
 * ensuring that the previous peripheral is released before the
 * next peripheral is activated.
 *
 * A FreeRTOS mutex serializes mode-switch requests to prevent
 * concurrent reconfiguration of the SPI controller.
 *
 * @note
 * The mutex protects mode transitions, but it does not automatically
 * synchronize arbitrary SPI transactions performed by client tasks.
 *
 * @warning
 * Do not request a mode transition from an LVGL callback while
 * holding the LVGL lock. Touchscreen shutdown may need to acquire
 * that same lock, resulting in a deadlock.
 */
class SPIShareManager
{
public:

    /**
     * @enum Mode
     * @brief Identifies the peripheral currently assigned to SPI3.
     */
    enum class Mode : uint8_t
    {
        NONE,   ///< No peripheral is currently active.
        TOUCH,  ///< SPI3 is configured for the XPT2046 touchscreen.
        SDCARD  ///< SPI3 is configured for the microSD card reader.
    };

    /**
     * @brief Callback function used to manage a peripheral lifecycle.
     *
     * @param context Pointer to the peripheral instance or user data.
     *
     * @return
     * - ESP_OK if the operation succeeds.
     * - An appropriate esp_err_t value if the operation fails.
     */
    using Callback = esp_err_t (*)(void *context);

    /**
     * @struct Client
     * @brief Describes a peripheral managed by the shared SPI controller.
     *
     * @details
     * Each client provides callbacks to initialize and release its
     * resources without directly managing the SPI bus itself.
     *
     * The start callback is invoked after SPI3 has been configured
     * for the peripheral.
     *
     * The stop callback is invoked before SPI3 is released or
     * reconfigured for another peripheral.
     */
    struct Client
    {
        Callback start = nullptr; ///< Initializes the peripheral driver.
        Callback stop = nullptr;  ///< Releases the peripheral driver.
        void *context = nullptr;  ///< Context passed to both callbacks.
    };

    /**
     * @brief Constructs the shared SPI manager.
     *
     * @details
     * Creates the FreeRTOS mutex used to serialize SPI mode transitions.
     *
     * The SPI bus is not initialized by the constructor.
     */
    SPIShareManager();

    /**
     * @brief Destroys the shared SPI manager.
     *
     * @warning
     * All client operations and tasks accessing this manager must
     * be stopped before destruction.
     */
    ~SPIShareManager();

    /// Prevent copying a manager that owns synchronization resources.
    SPIShareManager(const SPIShareManager &) = delete;

    /// Prevent assignment of a manager that owns synchronization resources.
    SPIShareManager &operator=(const SPIShareManager &) = delete;

    /**
     * @brief Registers the touchscreen and SD card clients.
     *
     * @details
     * Stores the lifecycle callbacks used when switching between
     * peripherals.
     *
     * This method does not initialize SPI3 or activate either client.
     *
     * @param touch Client representing the XPT2046 touchscreen.
     * @param sdcard Client representing the microSD card reader.
     *
     * @return
     * - ESP_OK if both clients are registered.
     * - ESP_ERR_NO_MEM if mutex allocation failed.
     * - ESP_ERR_INVALID_ARG if required callbacks are missing.
     * - ESP_ERR_INVALID_STATE if already configured.
     */
    esp_err_t init(Client touch, Client sdcard);

    /**
     * @brief Activates touchscreen mode on SPI3.
     *
     * @details
     * If the SD card is active, its stop callback is invoked first.
     * The existing SPI3 bus is then released and reinitialized
     * using the touchscreen GPIO configuration.
     *
     * Finally, the touchscreen start callback is invoked.
     *
     * If touchscreen mode is already active, no transition occurs.
     *
     * @return ESP_OK on success, otherwise an ESP-IDF error code.
     *
     * @warning
     * Do not call from a context holding the LVGL lock.
     */
    esp_err_t enter_touch_mode();

    /**
     * @brief Activates SD card mode on SPI3.
     *
     * @details
     * If the touchscreen is active, its stop callback is invoked
     * before the SPI bus is released.
     *
     * SPI3 is then reinitialized using the SD card GPIO mapping,
     * and the SD card start callback is invoked.
     *
     * If SD card mode is already active, no transition occurs.
     *
     * @return ESP_OK on success, otherwise an ESP-IDF error code.
     *
     * @warning
     * Touch input is unavailable while SD card mode is active.
     *
     * @warning
     * Close all SD files before switching back to touchscreen mode.
     */
    esp_err_t enter_sd_mode();

    /**
     * @brief Returns the currently recorded SPI operating mode.
     *
     * @return The active Mode value.
     *
     * @note
     * This method is intended for diagnostics and state inspection.
     * It does not acquire the manager mutex and should not be used
     * to synchronize concurrent operations.
     */
    Mode current_mode() const;

private:

    /**
     * @brief Hardware SPI controller managed by this class.
     *
     * SPI2_HOST is reserved for the TFT display.
     */
    static constexpr spi_host_device_t HOST = SPI3_HOST;

    /**
     * @brief Performs a complete SPI peripheral mode transition.
     *
     * @details
     * Acquires the manager mutex, stops the previous client,
     * releases SPI3, initializes the requested GPIO mapping,
     * and starts the new client.
     *
     * @param target Requested SPI operating mode.
     *
     * @return ESP_OK on success, otherwise an ESP-IDF error code.
     */
    esp_err_t switch_mode(Mode target);

    /**
     * @brief Initializes SPI3 using the GPIO mapping of a peripheral.
     *
     * @param mode TOUCH or SDCARD.
     *
     * @return Result of SPI bus initialization.
     */
    esp_err_t initialize_bus(Mode mode);

    /**
     * @brief Releases the currently initialized SPI3 bus.
     *
     * @details
     * Calls spi_bus_free() only when this manager has successfully
     * initialized the bus.
     *
     * @return ESP_OK on success, otherwise an ESP-IDF error code.
     *
     * @warning
     * All SPI devices must be removed before releasing the bus.
     */
    esp_err_t release_bus();

    // =====================================================
    // Registered peripheral clients
    // =====================================================

    Client touch_{};   ///< XPT2046 lifecycle callbacks.
    Client sdcard_{};  ///< SD card lifecycle callbacks.

    // =====================================================
    // Synchronization
    // =====================================================

    /**
     * @brief Mutex protecting SPI mode transitions.
     *
     * Prevents multiple tasks from reconfiguring SPI3 concurrently.
     */
    SemaphoreHandle_t mutex_ = nullptr;

    // =====================================================
    // Internal state
    // =====================================================

    Mode mode_ = Mode::NONE;      ///< Currently active peripheral.
    bool bus_initialized_ = false; ///< Whether SPI3 is initialized.
    bool configured_ = false;    ///< Whether clients are registered.
};
