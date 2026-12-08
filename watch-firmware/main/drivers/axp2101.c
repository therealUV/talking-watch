#include "axp2101.h"

#include "esp_check.h"

#define AXP_ADDR            0x34
#define REG_STATUS1         0x00  // bit5 VBUS good, bit3 battery present
#define REG_STATUS2         0x01  // bits7:5 = 001 charging; bit3 = 0 when VBUS in
#define REG_GAUGE_WDT_CTRL  0x18  // bit3 fuel gauge enable
#define REG_ADC_CHANNEL     0x30  // bit0 battery voltage measure
#define REG_ADC_VBAT_H      0x34  // 5 high bits
#define REG_ADC_VBAT_L      0x35
#define REG_BAT_DET_CTRL    0x68  // bit0 battery detection
#define REG_BAT_PERCENT     0xA4

static const char *TAG = "axp2101";
static i2c_master_dev_handle_t s_dev;

static esp_err_t rd(uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, val, 1, 100);
}

static esp_err_t set_bit(uint8_t reg, uint8_t bit)
{
    uint8_t v;
    ESP_RETURN_ON_ERROR(rd(reg, &v), TAG, "read 0x%02x", reg);
    uint8_t buf[2] = {reg, (uint8_t)(v | (1u << bit))};
    return i2c_master_transmit(s_dev, buf, 2, 100);
}

esp_err_t axp2101_init(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &s_dev), TAG, "add device");
    ESP_RETURN_ON_ERROR(set_bit(REG_BAT_DET_CTRL, 0), TAG, "batt detect");
    ESP_RETURN_ON_ERROR(set_bit(REG_ADC_CHANNEL, 0), TAG, "vbat adc");
    ESP_RETURN_ON_ERROR(set_bit(REG_GAUGE_WDT_CTRL, 3), TAG, "gauge");
    return ESP_OK;
}

esp_err_t axp2101_read(axp2101_status_t *out)
{
    uint8_t s1, s2, pct, h, l;
    ESP_RETURN_ON_ERROR(rd(REG_STATUS1, &s1), TAG, "status1");
    ESP_RETURN_ON_ERROR(rd(REG_STATUS2, &s2), TAG, "status2");
    out->battery_present = (s1 >> 3) & 1;
    out->usb_present = ((s1 >> 5) & 1) && !((s2 >> 3) & 1);
    out->charging = (s2 >> 5) == 0x01;
    out->percent = -1;
    out->battery_mv = 0;
    if (out->battery_present) {
        ESP_RETURN_ON_ERROR(rd(REG_BAT_PERCENT, &pct), TAG, "percent");
        ESP_RETURN_ON_ERROR(rd(REG_ADC_VBAT_H, &h), TAG, "vbat h");
        ESP_RETURN_ON_ERROR(rd(REG_ADC_VBAT_L, &l), TAG, "vbat l");
        out->percent = pct > 100 ? 100 : pct;
        out->battery_mv = (uint16_t)(((h & 0x1F) << 8) | l);
    }
    return ESP_OK;
}
