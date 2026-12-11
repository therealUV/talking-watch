#include "qmi8658.h"

#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define QMI_ADDR      0x6B
#define REG_WHO_AM_I  0x00  // expect 0x05
#define REG_CTRL1     0x02  // bit6 = register address auto-increment
#define REG_CTRL2     0x03  // accel: [6:4] full scale (000 = +-2g), [3:0] ODR
#define REG_CTRL7     0x08  // bit0 accel enable
#define REG_AX_L      0x35
#define REG_RESET     0x60  // write 0xB0 to soft-reset

#define CTRL2_2G_ODR_LOW 0x06  // +-2 g, ~117 Hz ODR (plenty for lift detection)

static const char *TAG = "qmi8658";
static i2c_master_dev_handle_t s_dev;

static esp_err_t wr(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_dev, buf, 2, 100);
}

esp_err_t qmi8658_init(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = QMI_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &s_dev), TAG, "add device");
    uint8_t reg = REG_WHO_AM_I, id = 0;
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(s_dev, &reg, 1, &id, 1, 100), TAG, "who_am_i");
    ESP_RETURN_ON_FALSE(id == 0x05, ESP_ERR_NOT_FOUND, TAG, "unexpected id 0x%02x", id);
    ESP_RETURN_ON_ERROR(wr(REG_RESET, 0xB0), TAG, "reset");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(wr(REG_CTRL1, 0x40), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(wr(REG_CTRL2, CTRL2_2G_ODR_LOW), TAG, "ctrl2");
    // battery: the accelerometer stays off until someone needs it (qmi8658_enable_accel)
    ESP_RETURN_ON_ERROR(wr(REG_CTRL7, 0x00), TAG, "ctrl7");
    return ESP_OK;
}

esp_err_t qmi8658_enable_accel(bool on)
{
    return wr(REG_CTRL7, on ? 0x01 : 0x00);
}

esp_err_t qmi8658_read_accel(int16_t *x_mg, int16_t *y_mg, int16_t *z_mg)
{
    uint8_t reg = REG_AX_L, d[6];
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(s_dev, &reg, 1, d, 6, 100), TAG, "accel");
    // +-2 g => 16384 LSB/g
    *x_mg = (int16_t)(((int32_t)(int16_t)(d[1] << 8 | d[0]) * 1000) / 16384);
    *y_mg = (int16_t)(((int32_t)(int16_t)(d[3] << 8 | d[2]) * 1000) / 16384);
    *z_mg = (int16_t)(((int32_t)(int16_t)(d[5] << 8 | d[4]) * 1000) / 16384);
    return ESP_OK;
}
