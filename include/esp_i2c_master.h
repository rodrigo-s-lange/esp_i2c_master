#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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

esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config);
#ifdef __cplusplus
}
#endif
