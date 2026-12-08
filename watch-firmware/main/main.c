// Talking watch for a child who can't read yet: tap -> a Hebrew voice says the time.
// Milestone 2: Wi-Fi setup portal, SNTP (Israel time), big digits, tap -> time clip.
#include <time.h>

#include "audio.h"
#include "board.h"
#include "bsp/esp-bsp.h"
#include "clip_name.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "settings.h"
#include "storage.h"
#include "ui.h"

static const char *TAG = "app";
static settings_t s_settings;

// Parent page "test speak" (milestone 4 adds the PIN check). Plays a fixed task clip.
static esp_err_t test_speak_get(httpd_req_t *req)
{
    const char *seq[] = {"task/brush_teeth_now.mp3"};
    bool ok = audio_play(seq, 1);
    httpd_resp_sendstr(req, ok ? "speaking" : "busy");
    return ESP_OK;
}

static void http_ready(httpd_handle_t server)
{
    httpd_uri_t u = {.uri = "/api/test_speak", .method = HTTP_GET, .handler = test_speak_get};
    httpd_register_uri_handler(server, &u);
}

static void speak_time(void)
{
    if (!net_time_valid()) {
        return;  // no clip for an unknown time
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char time_clip[32];
    clip_time_path(tm.tm_hour, tm.tm_min, time_clip, sizeof time_clip);
    const char *seq[] = {time_clip};
    if (audio_play(seq, 1)) {
        ESP_LOGI(TAG, "speak %d:%02d", clip_hour12(tm.tm_hour), tm.tm_min);
    }
}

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

static void request_setup_and_restart(void)
{
    nvs_handle_t h;
    if (nvs_open("watch", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "force_setup", 1);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGW(TAG, "BOOT held 5 s: restarting into Wi-Fi setup");
    esp_restart();
}

static void app_task(void *arg)
{
    int tick = 0;
    for (;;) {
        board_button_t b = board_poll_buttons();
        if (b == BTN_BOOT_LONG) {
            request_setup_and_restart();
        }
        if (tick % 5 == 0) {  // every 250 ms
            time_t now = time(NULL);
            struct tm tm;
            localtime_r(&now, &tm);
            ui_update_clock(net_time_valid(), tm.tm_hour, tm.tm_min);
        }
        ui_set_speaking(audio_busy(), audio_level());
        if (tick % 200 == 0) {  // every 10 s
            axp2101_status_t st;
            if (board_battery(&st)) {
                ui_update_battery(st.percent, st.charging);
            }
        }
        tick++;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void app_main(void)
{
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
    ESP_LOGI(TAG, "display started");
    ui_init(speak_time);
    ui_set_brightness(s_settings.brightness);
    ESP_LOGI(TAG, "ui built; internal free %u KB (largest %u KB), PSRAM free %u KB",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));

    bool setup = take_force_setup_flag();
    net_set_http_ready_cb(http_ready);
    net_start(setup);
    ESP_LOGI(TAG, "net started, state %d", net_state());
    if (net_state() == NET_SETUP_AP) {
        ui_show_setup();
    } else {
        ui_show_clock();
    }
    // this image booted fine: cancel OTA rollback
    esp_ota_mark_app_valid_cancel_rollback();
    xTaskCreatePinnedToCore(app_task, "app", 4096, NULL, 4, NULL, 0);
}
