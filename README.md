# es-i2c-master

Base I2C master component for bus bring-up, probing, and generic device access.

## Purpose

- initialize and own one I2C master bus
- scan 7-bit devices
- perform raw reads and writes
- perform register-based reads and writes
- expose optional AT commands for live diagnostics and exploration

## Why this component matters

`esp_i2c_master` is a framework base component.

It is meant to do two jobs well:

- provide a reusable I2C master API for production components
- make early device exploration possible before a dedicated driver exists

If a new I2C device cannot be validated with this component first, the base
component is still too weak.

## Public API

```c
esp_err_t esp_i2c_master_init(bool log_enabled, bool at_enabled);
esp_err_t esp_i2c_master_deinit(void);
bool esp_i2c_master_is_initialized(void);

esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config);
bool esp_i2c_master_is_configured(void);
esp_err_t esp_i2c_master_get_config(esp_i2c_master_config_t *out_config);
esp_err_t esp_i2c_master_get_bus_handle(i2c_master_bus_handle_t *out_bus);

esp_err_t esp_i2c_master_scan(uint8_t *addresses, size_t max_addresses, size_t *out_count);
esp_err_t esp_i2c_master_write(uint8_t address, const uint8_t *data, size_t data_len);
esp_err_t esp_i2c_master_read(uint8_t address, uint8_t *data, size_t data_len);
esp_err_t esp_i2c_master_write_register(uint8_t address, uint8_t reg, const uint8_t *data, size_t data_len);
esp_err_t esp_i2c_master_read_register(uint8_t address, uint8_t reg, uint8_t *data, size_t data_len);
```

## Model

- owns one bus instance at a time
- uses the ESP-IDF I2C master driver directly
- claims SDA/SCL in `esp_pins` when available
- releases the configured bus if another subsystem preempts those pins through `esp_pins`
- supports AT-driven device exploration before a dedicated device component exists

## AT workflow

Typical bring-up flow:

1. configure the bus
2. scan addresses
3. read a device ID register
4. read or write one control register
5. only then create a dedicated device component if needed

Example:

```text
AT+ESP=I2C_MASTER,8,9,400000
AT+I2C=SCAN
AT+I2C=REGRD,0x76,0xD0,1
AT+I2C=REGWR,0x76,0xF4,0x27
AT+I2C=REGRD,0x76,0xF7,6
```

## Practical notes

- addresses, registers, and payload bytes accept decimal or `0x`-prefixed values
- raw reads are useful for devices that stream data after a command phase
- register reads are the preferred path for common sensors and controllers
- output is intentionally operator-friendly, with compact hex output in AT mode

## Notes

- `esp_i2c_master` is a base framework component, not only an internal helper
- it is intended to support both final firmware use and hardware bring-up
- generic access should be sufficient to validate new devices before writing a dedicated component
