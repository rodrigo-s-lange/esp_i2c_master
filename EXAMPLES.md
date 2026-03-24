# Examples

## Minimal API example

```c
ESP_ERROR_CHECK(esp_i2c_master_init(true, false));

esp_i2c_master_config_t cfg = {
    .port_num = 0,
    .sda_gpio_num = 8,
    .scl_gpio_num = 9,
    .clock_hz = 400000,
};

ESP_ERROR_CHECK(esp_i2c_master_configure(&cfg));
```

## Register read example

```c
uint8_t who_am_i = 0;
ESP_ERROR_CHECK(esp_i2c_master_read_register(0x68, 0x75, &who_am_i, 1));
```

## AT exploration example

```text
AT+ESP=I2C_MASTER,8,9,400000
AT+I2C=SCAN
AT+I2C=REGRD,0x40,0x00,1
AT+I2C=REGWR,0x40,0x00,0x10
```

## Sensor bring-up example

### SI7021

```text
AT+I2C=REGRD,0x40,0xE7,1
AT+I2C=WR,0x40,0xE3
AT+I2C=RD,0x40,2
```

### BMP280

```text
AT+I2C=REGRD,0x76,0xD0,1
AT+I2C=REGWR,0x76,0xF4,0x27
AT+I2C=REGRD,0x76,0xF7,6
```
