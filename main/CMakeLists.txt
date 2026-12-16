idf_component_register(
    SRCS "main.c" "sprites.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2c u8g2 esp_timer drv_ble drv_buttons drv_buzzer
)