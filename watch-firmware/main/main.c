// Talking watch for a child who can't read yet: a short press on the power button -> a Hebrew voice says the time (and the next task).
// Boot: NVS -> settings -> board -> filesystem -> audio -> display -> app (schedule + screens) -> network.
#include "app.h"
#include "audio.h"
#include "board.h"
#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_pm.h"
#include "net.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "settings.h"
#include "storage.h"
#include "ui.h"
#include "web.h"

static const char *TAG = "main";
static settings_t s_settings;

static bool take_force_setup_flag(void)
{
    nvs_handle_t h;
    uint8_t v = 0;
    if (nvs_open("watch", NVS_READWRITE, &h) == ESP_OK) {
        nvs_get_u8(h, "force_setup", &v);
        if (v) {
            nvs_erase_key(h, "force_setup");
            nvs_commit(h);
        }
        nvs_close(h);
    }
    return v != 0;
}

// Battery: let the CPU drop from 240 to 80 MHz whenever nothing holds an ESP_PM_CPU_FREQ_MAX lock
// (the app holds one while the screen is lit, audio while it plays). 80 MHz keeps the APB clock
// unchanged, so the display QSPI, I2S and I2C timings stay as they are. No light sleep yet: that
// needs a test on the device (octal PSRAM, QSPI panel, USB console).
static void power_init(void)
{
    esp_pm_config_t pm = {.max_freq_mhz = 240, .min_freq_mhz = 80, .light_sleep_enable = false};
    esp_err_t err = esp_pm_configure(&pm);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "power management off: %s", esp_err_to_name(err));
    }
}

void app_main(void)
{
    power_init();
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    settings_load(&s_settings);
    board_init();
    storage_mount();
    audio_init(s_settings.volume);

    bsp_display_start();
    ui_set_brightness(s_settings.brightness);

    bool setup = take_force_setup_flag();
    net_set_http_ready_cb(web_register);
    net_start(setup);
    if (net_state() == NET_SETUP_AP) {
        ui_show_setup();
    } else {
        app_start(&s_settings);
    }
    ESP_LOGI(TAG, "up; internal free %u KB, PSRAM free %u KB",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    esp_ota_mark_app_valid_cancel_rollback();  // this image booted fine: cancel OTA rollback
}
