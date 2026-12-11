#include "board.h"

#include <stdlib.h>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "drivers/qmi8658.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "board";

#define PIN_BOOT GPIO_NUM_0
#define PIN_PWR  GPIO_NUM_3

#define BOOT_LONG_US      (5 * 1000 * 1000)
#define PWR_DOUBLE_GAP_US (400 * 1000)
#define MOTION_MG         350  // sum of |delta| across axes between two 100 ms samples

static bool s_axp_ok, s_imu_ok;

void board_init(void)
{
    ESP_ERROR_CHECK(bsp_i2c_init());
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    s_axp_ok = axp2101_init(bus) == ESP_OK;
    s_imu_ok = qmi8658_init(bus) == ESP_OK;
    if (!s_axp_ok || !s_imu_ok) {
        ESP_LOGW(TAG, "AXP2101 %s, QMI8658 %s", s_axp_ok ? "ok" : "FAIL", s_imu_ok ? "ok" : "FAIL");
    }
    gpio_config_t io = {.pin_bit_mask = (1ULL << PIN_BOOT) | (1ULL << PIN_PWR), .mode = GPIO_MODE_INPUT};
    gpio_config(&io);
}

bool board_battery(axp2101_status_t *out)
{
    return s_axp_ok && axp2101_read(out) == ESP_OK;
}

board_button_t board_poll_buttons(void)
{
    static int64_t boot_down, pwr_last_release;
    static bool boot_was, pwr_was, boot_fired, pwr_pending;
    int64_t now = esp_timer_get_time();
    board_button_t ev = BTN_NONE;

    bool boot = gpio_get_level(PIN_BOOT) == 0;
    if (boot && !boot_was) {
        boot_down = now;
        boot_fired = false;
    }
    if (boot && !boot_fired && now - boot_down >= BOOT_LONG_US) {
        boot_fired = true;
        ev = BTN_BOOT_LONG;
    }
    boot_was = boot;

    bool pwr = gpio_get_level(PIN_PWR) == 1;
    if (!pwr && pwr_was) {  // release
        if (pwr_pending && now - pwr_last_release < PWR_DOUBLE_GAP_US) {
            pwr_pending = false;
            ev = BTN_PWR_DOUBLE;
        } else {
            pwr_pending = true;
            pwr_last_release = now;
        }
    }
    if (pwr_pending && now - pwr_last_release >= PWR_DOUBLE_GAP_US) {
        pwr_pending = false;
        if (ev == BTN_NONE) {
            ev = BTN_PWR_SHORT;
        }
    }
    pwr_was = pwr;
    return ev;
}

bool board_poll_motion(void)
{
    static int16_t px, py, pz;
    static int samples;
    if (!s_imu_ok) {
        return false;
    }
    static bool accel_on;
    if (!accel_on) {  // off after board_init to save battery; on from the first caller
        accel_on = qmi8658_enable_accel(true) == ESP_OK;
        return false;
    }
    int16_t x, y, z;
    if (qmi8658_read_accel(&x, &y, &z) != ESP_OK) {
        return false;
    }
    int d = abs(x - px) + abs(y - py) + abs(z - pz);
    px = x, py = y, pz = z;
    return ++samples > 2 && d > MOTION_MG;
}
