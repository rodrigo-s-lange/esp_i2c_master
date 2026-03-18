# Examples

## Minimal

`c
#include "esp_i2c_master.h"

ESP_ERROR_CHECK(esp_i2c_master_init(false, false));
`

## Configure after init

`c
ESP_ERROR_CHECK(esp_i2c_master_init(true, false));

esp_i2c_master_config_t cfg = {0};
ESP_ERROR_CHECK(esp_i2c_master_configure(&cfg));
`
"@

   = @"
# AT Commands

This component does not register AT commands yet.

The t_enabled parameter is reserved so the public API does not need to break when AT support is added later.
