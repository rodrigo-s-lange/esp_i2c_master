# esp_i2c_master

Runtime-ready skeleton for generic I2C master probing and device bring-up.

## Status

This repository currently provides a compileable project skeleton aligned with the runtime/component model used in the project.

## Public contract

- $func_init(bool log_enabled, bool at_enabled)
- $func_deinit(void)
- $func_is_initialized(void)
- esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config);

## Notes

- t_enabled is reserved for future command integration.
- The component is intentionally minimal while the hardware and protocol requirements are being refined.
- The implementation avoids blocking API and hidden side effects.
