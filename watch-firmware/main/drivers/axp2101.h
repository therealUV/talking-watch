// Minimal AXP2101 PMIC driver: battery %, voltage, charging and USB state.
// Registers from XPowersLib (AXP2101Constants.h / XPowersAXP2101.tpp), I2C addr 0x34
// (schematic: UP1 on ESP32_SCL=GPIO14 / ESP32_SDA=GPIO15).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

typedef struct {
    bool battery_present;
    bool usb_present;
    bool charging;
    int percent;          // 0..100, -1 if no battery
    uint16_t battery_mv;  // 0 if no battery
} axp2101_status_t;

esp_err_t axp2101_init(i2c_master_bus_handle_t bus);
esp_err_t axp2101_read(axp2101_status_t *out);
