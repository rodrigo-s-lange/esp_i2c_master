#include <string.h>

#include "esp_log.h"
#include "esp_i2c_master.h"

static const char *TAG = "esp_i2c_master";
static bool s_initialized = false;
static bool s_log_enabled = false;
static bool s_at_enabled = false;

#define I2C_MASTER_LOGI(...) do { if (s_log_enabled) ESP_LOGI(TAG, __VA_ARGS__); } while (0)

esp_err_t esp_i2c_master_init(bool log_enabled, bool at_enabled)
{
    if (s_initialized) return ESP_ERR_INVALID_STATE;

    s_log_enabled = log_enabled;
    s_at_enabled = at_enabled;
    s_initialized = true;
    I2C_MASTER_LOGI("initialized (AT=%s)", s_at_enabled ? "reserved" : "off");
    return ESP_OK;
}

esp_err_t esp_i2c_master_deinit(void)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;

    s_initialized = false;
    s_log_enabled = false;
    s_at_enabled = false;
    return ESP_OK;
}

bool esp_i2c_master_is_initialized(void)
{
    return s_initialized;
}
static esp_i2c_master_config_t s_config = {0};

esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;
    if (config == NULL || config->port_num < 0 || config->sda_gpio_num < 0 || config->scl_gpio_num < 0 || config->clock_hz == 0U) return ESP_ERR_INVALID_ARG;
    s_config = *config;
    I2C_MASTER_LOGI("configured port=%d sda=%d scl=%d hz=%u", s_config.port_num, s_config.sda_gpio_num, s_config.scl_gpio_num, (unsigned)s_config.clock_hz);
    return ESP_OK;
}
