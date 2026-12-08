idf_component_register(SRCS "main.c" "drivers/axp2101.c" "drivers/qmi8658.c"
                       INCLUDE_DIRS "."
                       REQUIRES core esp_driver_gpio esp_driver_i2c esp_psram spi_flash)
