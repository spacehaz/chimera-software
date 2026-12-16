idf_component_register(
    SRCS "drv_buzzer.c"
    INCLUDE_DIRS "."
    REQUIRES esp_common
    PRIV_REQUIRES esp_driver_ledc
)