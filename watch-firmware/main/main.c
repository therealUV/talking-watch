// Milestone 1: board bring-up for the Waveshare ESP32-S3-Touch-AMOLED-1.75C.
//   - prints chip / flash / PSRAM sizes and an I2C bus scan (RTC present at 0x51?)
//   - display colour test, then a touch tester (coordinates on screen + serial log)
//   - beep at boot and on every tap (ES8311 + NS4150B)
//   - battery %, voltage, charging from the AXP2101 every second
//   - IMU motion events from the QMI8658, PWR / BOOT button edges
// Pins: all from the 1.75C schematic, matching the Waveshare BSP header
// (managed_components/waveshare__esp32_s3_touch_amoled_1_75c/include/bsp/esp32_s3_touch_amoled_1_75c.h).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "drivers/axp2101.h"
#include "drivers/qmi8658.h"
#include "esp_chip_info.h"
#include "esp_codec_dev.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "bringup";

#define PIN_BOOT_BTN GPIO_NUM_0  // schematic Key1 -> GPIO0, pulled up, low when pressed
#define PIN_PWR_SYS  GPIO_NUM_3  // schematic net SYS_OUT -> GPIO3, high while PWR pressed

#define BEEP_RATE 22050

static QueueHandle_t s_beep_q;
static lv_obj_t *s_info, *s_dot;
static bool s_rtc_present, s_imu_ok, s_axp_ok;

static void log_system(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash = 0;
    esp_flash_get_physical_size(NULL, &flash);
    ESP_LOGI(TAG, "chip rev %d, %d cores, flash %lu MB (physical), PSRAM %u KB", chip.revision, chip.cores,
             (unsigned long)(flash / (1024 * 1024)), (unsigned)(esp_psram_get_size() / 1024));
}

static void scan_i2c(i2c_master_bus_handle_t bus)
{
    char line[160] = "";
    int n = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(bus, a, 50) == ESP_OK) {
            n += snprintf(line + n, sizeof line - n, " 0x%02X", a);
            if (a == 0x51) {
                s_rtc_present = true;
            }
        }
    }
    // expected: 0x18 ES8311, 0x34 AXP2101, 0x40 ES7210, 0x5A CST9217, 0x6B QMI8658
    ESP_LOGI(TAG, "I2C devices:%s", line);
    ESP_LOGI(TAG, "RTC (PCF85063 @0x51): %s", s_rtc_present ? "PRESENT" : "not present -> SNTP + ESP32 clock only");
}

static void audio_task(void *arg)
{
    esp_codec_dev_handle_t spk = bsp_audio_codec_speaker_init();
    if (!spk) {
        ESP_LOGE(TAG, "speaker init failed");
        vTaskDelete(NULL);
    }
    esp_codec_dev_set_out_vol(spk, 60);
    esp_codec_dev_sample_info_t fs = {.bits_per_sample = 16, .channel = 1, .sample_rate = BEEP_RATE};
    esp_codec_dev_open(spk, &fs);

    const int n = BEEP_RATE / 4;  // 250 ms
    int16_t *pcm = malloc(n * sizeof(int16_t));
    for (int i = 0; i < n; i++) {
        float env = i < 300 ? i / 300.0f : (i > n - 600 ? (n - i) / 600.0f : 1.0f);  // no clicks
        pcm[i] = (int16_t)(sinf(2.0f * (float)M_PI * 880.0f * i / BEEP_RATE) * 12000.0f * env);
    }
    int dummy;
    for (;;) {
        if (xQueueReceive(s_beep_q, &dummy, portMAX_DELAY)) {
            esp_codec_dev_write(spk, pcm, n * sizeof(int16_t));
            ESP_LOGI(TAG, "beep");
        }
    }
}

static void beep(void)
{
    int one = 1;
    xQueueSend(s_beep_q, &one, 0);
}

static void touch_cb(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    lv_obj_set_pos(s_dot, p.x - 20, p.y - 20);
    lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        ESP_LOGI(TAG, "touch down x=%d y=%d", (int)p.x, (int)p.y);
        beep();
    }
}

static void color_test(void)
{
    const uint32_t colors[] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x7C3AED, 0x000000};
    for (size_t i = 0; i < sizeof colors / sizeof colors[0]; i++) {
        bsp_display_lock(UINT32_MAX);
        lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(colors[i]), 0);
        bsp_display_unlock();
        vTaskDelay(pdMS_TO_TICKS(700));
    }
}

static void build_test_screen(void)
{
    bsp_display_lock(UINT32_MAX);
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ring = lv_arc_create(scr);  // shows where the round glass edge is
    lv_obj_set_size(ring, 458, 458);
    lv_obj_center(ring);
    lv_arc_set_bg_angles(ring, 0, 360);
    lv_arc_set_value(ring, 0);
    lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_color(ring, lv_color_hex(0xA78BFA), LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring, 6, LV_PART_MAIN);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);

    s_info = lv_label_create(scr);
    lv_obj_set_style_text_color(s_info, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_info, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_align(s_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_info, "bring-up");
    lv_obj_center(s_info);

    s_dot = lv_obj_create(scr);
    lv_obj_set_size(s_dot, 40, 40);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_dot, lv_color_hex(0xF472B6), 0);
    lv_obj_set_style_border_width(s_dot, 0, 0);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_add_event_cb(scr, touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, touch_cb, LV_EVENT_PRESSING, NULL);
    bsp_display_unlock();
}

static void status_task(void *arg)
{
    int last_boot = 1, last_pwr = 0;
    int16_t px = 0, py = 0, pz = 0;
    int tick = 0;
    char buf[200];
    for (;;) {
        int b = gpio_get_level(PIN_BOOT_BTN), p = gpio_get_level(PIN_PWR_SYS);
        if (b != last_boot) {
            ESP_LOGI(TAG, "BOOT button %s", b ? "released" : "pressed");
            last_boot = b;
        }
        if (p != last_pwr) {
            ESP_LOGI(TAG, "PWR button %s", p ? "pressed" : "released");
            last_pwr = p;
        }
        if (s_imu_ok) {
            int16_t x, y, z;
            if (qmi8658_read_accel(&x, &y, &z) == ESP_OK) {
                int d = abs(x - px) + abs(y - py) + abs(z - pz);
                if (tick > 2 && d > 250) {
                    ESP_LOGI(TAG, "IMU motion: delta=%d mg (x=%d y=%d z=%d)", d, x, y, z);
                }
                px = x, py = y, pz = z;
            }
        }
        if (tick % 10 == 0) {
            axp2101_status_t st = {0};
            if (s_axp_ok && axp2101_read(&st) == ESP_OK) {
                ESP_LOGI(TAG, "battery: present=%d %d%% %u mV, charging=%d, usb=%d", st.battery_present, st.percent,
                         st.battery_mv, st.charging, st.usb_present);
            }
            snprintf(buf, sizeof buf, "BAT %d%% %umV %s\nRTC: %s\nIMU: %s\ntap = beep", st.percent, st.battery_mv,
                     st.charging ? "CHG" : (st.usb_present ? "USB" : ""), s_rtc_present ? "yes" : "no",
                     s_imu_ok ? "ok" : "FAIL");
            bsp_display_lock(UINT32_MAX);
            lv_label_set_text(s_info, buf);
            bsp_display_unlock();
        }
        tick++;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void app_main(void)
{
    log_system();

    ESP_ERROR_CHECK(bsp_i2c_init());
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    scan_i2c(bus);
    s_axp_ok = axp2101_init(bus) == ESP_OK;
    s_imu_ok = qmi8658_init(bus) == ESP_OK;
    ESP_LOGI(TAG, "AXP2101 %s, QMI8658 %s", s_axp_ok ? "ok" : "FAIL", s_imu_ok ? "ok" : "FAIL");

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_BOOT_BTN) | (1ULL << PIN_PWR_SYS),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&io);

    s_beep_q = xQueueCreate(4, sizeof(int));
    xTaskCreate(audio_task, "audio", 4096, NULL, 5, NULL);
    beep();

    bsp_display_start();
    bsp_display_backlight_on();
    color_test();
    build_test_screen();
    xTaskCreate(status_task, "status", 4096, NULL, 4, NULL);
}
