// Talking watch for a child who can't read yet: tap -> a Hebrew voice says the time.
// Milestone 3: screens + princess moods, driven by a demo flow (milestone 4 drives them from the schedule).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio.h"
#include "board.h"
#include "bsp/esp-bsp.h"
#include "clip_name.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "net.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "settings.h"
#include "sticker_pick.h"
#include "storage.h"
#include "ui.h"

static const char *TAG = "app";
static settings_t s_settings;

// ---- demo flow (milestone 3). UI callbacks run inside the LVGL task, so they only post events here.
typedef enum { EV_NOW_TAP, EV_DONE, EV_SKIP, EV_DEMO } app_event_t;
typedef struct {
    app_event_t ev;
    char arg[16];
} app_msg_t;
static QueueHandle_t s_events;

#define DEMO_ICON "toothbrush"
#define DEMO_TASK "brush_teeth"
static int64_t s_doing_end_ms, s_return_ms;  // 0 = not running
static int s_doing_total_s = 180;
static uint16_t s_sticker_counts[STICKER_COUNT];

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void post(app_event_t ev, const char *arg)
{
    app_msg_t m = {.ev = ev};
    if (arg) {
        strlcpy(m.arg, arg, sizeof m.arg);
    }
    xQueueSend(s_events, &m, 0);
}

static void on_now_tap(void) { post(EV_NOW_TAP, NULL); }
static void on_done(void) { post(EV_DONE, NULL); }
static void on_skip(void) { post(EV_SKIP, NULL); }

static void play_task_clip(const char *task, bool now)
{
    char clip[40];
    if (clip_task_path(task, now, clip, sizeof clip) == 0) {
        const char *seq[] = {clip};
        audio_play(seq, 1);
    }
}

static void sync_sticker_ui(void)
{
    uint8_t c[STICKER_COUNT];
    for (int i = 0; i < STICKER_COUNT; i++) {
        c[i] = s_sticker_counts[i] > 255 ? 255 : s_sticker_counts[i];
    }
    ui_set_sticker_counts(c);
}

static void handle(const app_msg_t *m)
{
    switch (m->ev) {
    case EV_NOW_TAP:
        s_doing_total_s = 180;
        s_doing_end_ms = now_ms() + s_doing_total_s * 1000LL;
        ui_show_doing(DEMO_ICON, s_doing_total_s);
        break;
    case EV_DONE: {
        s_doing_end_ms = 0;
        int k = sticker_pick(s_sticker_counts, STICKER_COUNT, esp_random());
        s_sticker_counts[k]++;
        sync_sticker_ui();
        ui_show_done(k);
        s_return_ms = now_ms() + 8000;
        break;
    }
    case EV_SKIP:
        s_doing_end_ms = 0;
        ui_show_skipped();
        s_return_ms = now_ms() + 3000;
        break;
    case EV_DEMO: {
        const char *a = m->arg;
        s_doing_end_ms = s_return_ms = 0;
        if (!strcmp(a, "soon")) {
            ui_show_clock();
            ui_set_soon(DEMO_ICON);
            play_task_clip(DEMO_TASK, false);
        } else if (!strcmp(a, "now")) {
            ui_set_soon(NULL);
            ui_show_now(DEMO_ICON);
            play_task_clip(DEMO_TASK, true);
        } else if (!strcmp(a, "doing")) {
            post(EV_NOW_TAP, NULL);
        } else if (!strcmp(a, "done")) {
            post(EV_DONE, NULL);
        } else if (!strcmp(a, "skipped")) {
            post(EV_SKIP, NULL);
        } else if (!strcmp(a, "missed")) {
            ui_show_missed(DEMO_ICON);
            s_return_ms = now_ms() + 4000;
        } else if (!strcmp(a, "night") || !strcmp(a, "day")) {
            ui_set_night(a[0] == 'n');
            ui_show_clock();
        } else {
            ui_set_soon(NULL);
            ui_show_clock();
        }
        break;
    }
    }
}

// GET /api/demo?s=soon|now|doing|done|skipped|missed|night|day|clock  (milestone 4 adds the PIN check)
static esp_err_t demo_get(httpd_req_t *req)
{
    char q[48] = "", v[16] = "clock";
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK) {
        httpd_query_key_value(q, "s", v, sizeof v);
    }
    post(EV_DEMO, v);
    httpd_resp_sendstr(req, v);
    return ESP_OK;
}

// GET /api/volume?v=0..100: set + save the speaker volume, then say the test clip at that level
static esp_err_t volume_get(httpd_req_t *req)
{
    char q[24] = "", v[8] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "v", v, sizeof v) == ESP_OK) {
        int vol = atoi(v);
        s_settings.volume = vol < 0 ? 0 : (vol > 100 ? 100 : vol);
        audio_set_volume(s_settings.volume);
        settings_save(&s_settings);
        play_task_clip(DEMO_TASK, true);
    }
    char out[8];
    snprintf(out, sizeof out, "%d", s_settings.volume);
    httpd_resp_sendstr(req, out);
    return ESP_OK;
}

// GET /demo: big buttons for the demo screens (the result shows on the watch, not the phone)
static const char DEMO_PAGE[] =
    "<!doctype html><html lang=he dir=rtl><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'><title>הדגמה</title>"
    "<style>body{font-family:system-ui;background:#111;color:#eee;margin:16px}h1{font-size:22px}"
    "button{display:block;width:100%;margin:8px 0;padding:16px;font-size:20px;border:0;border-radius:14px;"
    "background:#7C3AED;color:#fff}button:active{background:#A78BFA}#s{color:#A78BFA;min-height:1.4em}</style>"
    "<h1>הדגמת מסכי השעון</h1><p>התוצאה מופיעה על מסך השעון.</p><p id=s></p>"
    "<label>עוצמת קול: <b id=vv></b></label>"
    "<input id=vol type=range min=40 max=100 step=5 style='width:100%;height:40px'>"
    "<button data-s=clock>שעון</button><button data-s=soon>עוד מעט (מברשת שיניים)</button>"
    "<button data-s=now>עכשיו</button><button data-s=doing>בביצוע (טבעת)</button>"
    "<button data-s=done>סיימה! (מתנה ומדבקה)</button><button data-s=skipped>דילגה</button>"
    "<button data-s=missed>פספסה</button><button data-s=night>מצב לילה</button><button data-s=day>מצב יום</button>"
    "<script>document.querySelectorAll('button').forEach(b=>b.onclick=()=>fetch('/api/demo?s='+b.dataset.s)"
    ".then(()=>{document.getElementById('s').textContent='נשלח: '+b.textContent}));"
    "const r=document.getElementById('vol'),vv=document.getElementById('vv');"
    "fetch('/api/volume').then(x=>x.text()).then(t=>{r.value=t;vv.textContent=t});"
    "r.onchange=()=>fetch('/api/volume?v='+r.value).then(x=>x.text()).then(t=>vv.textContent=t)</script></html>";

static esp_err_t demo_page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, DEMO_PAGE, HTTPD_RESP_USE_STRLEN);
}

static void http_ready(httpd_handle_t server)
{
    httpd_uri_t u = {.uri = "/api/demo", .method = HTTP_GET, .handler = demo_get};
    httpd_register_uri_handler(server, &u);
    httpd_uri_t vu = {.uri = "/api/volume", .method = HTTP_GET, .handler = volume_get};
    httpd_register_uri_handler(server, &vu);
    httpd_uri_t p = {.uri = "/demo", .method = HTTP_GET, .handler = demo_page_get};
    httpd_register_uri_handler(server, &p);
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
        app_msg_t m;
        while (xQueueReceive(s_events, &m, 0)) {
            handle(&m);
        }
        int64_t t = now_ms();
        if (s_doing_end_ms) {
            int left = (int)((s_doing_end_ms - t) / 1000);
            if (tick % 10 == 0) {
                ui_update_doing(left);
            }
            if (left <= 0) {  // ran out: counts as missed (milestone 4 uses the schedule's expiry)
                s_doing_end_ms = 0;
                ui_show_missed(DEMO_ICON);
                s_return_ms = t + 4000;
            }
        }
        if (s_return_ms && t >= s_return_ms) {
            s_return_ms = 0;
            ui_show_clock();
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
    s_events = xQueueCreate(8, sizeof(app_msg_t));
    ui_callbacks_t cb = {.on_clock_tap = speak_time, .on_now_tap = on_now_tap, .on_done = on_done, .on_skip = on_skip};
    ui_init(&cb);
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
