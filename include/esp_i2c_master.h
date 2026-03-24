#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int port_num;
    int sda_gpio_num;
    int scl_gpio_num;
    uint32_t clock_hz;
} esp_i2c_master_config_t;
/**
 * @brief Initialize component.
 *
 * @param log_enabled Enable internal component logs.
 * @param at_enabled  Reserved for future AT integration.
 */
esp_err_t esp_i2c_master_init(bool log_enabled, bool at_enabled);

/**
 * @brief Deinitialize component and release all owned resources.
 */
esp_err_t esp_i2c_master_deinit(void);

/**
 * @brief Report whether component is initialized.
 */
bool esp_i2c_master_is_initialized(void);

/**
 * @brief Configure and own one I2C master bus instance.
 *
 * @param config Bus configuration to apply.
 */
esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config);

/**
 * @brief Report whether the I2C bus has already been configured.
 */
bool esp_i2c_master_is_configured(void);

/**
 * @brief Get the active I2C master configuration.
 *
 * @param out_config Output structure for the current configuration.
 */
esp_err_t esp_i2c_master_get_config(esp_i2c_master_config_t *out_config);

/**
 * @brief Get the configured master bus handle for driver reuse.
 *
 * The returned handle remains owned by `esp_i2c_master`.
 *
 * @param out_bus Output bus handle.
 */
esp_err_t esp_i2c_master_get_bus_handle(i2c_master_bus_handle_t *out_bus);

/**
 * @brief Scan the configured I2C bus for responsive 7-bit devices.
 *
 * @param addresses     Optional output array for found addresses.
 * @param max_addresses Capacity of @p addresses.
 * @param out_count     Number of found addresses written to @p addresses.
 */
esp_err_t esp_i2c_master_scan(uint8_t *addresses, size_t max_addresses, size_t *out_count);

/**
 * @brief Write raw bytes to a 7-bit I2C device.
 */
esp_err_t esp_i2c_master_write(uint8_t address, const uint8_t *data, size_t data_len);

/**
 * @brief Read raw bytes from a 7-bit I2C device.
 */
esp_err_t esp_i2c_master_read(uint8_t address, uint8_t *data, size_t data_len);

/**
 * @brief Write bytes starting at a device register.
 */
esp_err_t esp_i2c_master_write_register(uint8_t address, uint8_t reg, const uint8_t *data, size_t data_len);

/**
 * @brief Read bytes starting at a device register.
 */
esp_err_t esp_i2c_master_read_register(uint8_t address, uint8_t reg, uint8_t *data, size_t data_len);
#ifdef __cplusplus
}
#endif
