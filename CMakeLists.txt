idf_component_register(
    SRCS "esp_i2c_master.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_system log esp_driver_i2c esp_at esp_pins
)
