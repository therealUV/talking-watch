// Minimal QMI8658 accelerometer driver for "lift to wake".
// Registers from SensorLib (QMI8658Constants.h); I2C addr 0x6B (schematic U3, SDO/SA0 strap "0X6B").
// INT1 -> GPIO21 (schematic net QMI_INT1). INT2 is not routed to the ESP32 on the 1.75C.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

esp_err_t qmi8658_init(i2c_master_bus_handle_t bus);
// Acceleration in milli-g.
// Accelerometer on/off (off after init, to save battery).
esp_err_t qmi8658_enable_accel(bool on);
esp_err_t qmi8658_read_accel(int16_t *x_mg, int16_t *y_mg, int16_t *z_mg);
