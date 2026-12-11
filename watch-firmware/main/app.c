#include "app.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "assets_gen.h"
#include "audio.h"
#include "board.h"
#include "clip_name.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "eventlog.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "net.h"
#include "nvs.h"
#include "sched_store.h"
#include "sticker_pick.h"
#include "taskdb.h"
#include "ui.h"

static const char *TAG = "app";

typedef enum { EV_TAP_CLOCK, EV_PWR_SHORT, EV_TAP_NOW, EV_DONE, EV_SKIP, EV_NIGHT_TOGGLE, EV_VOL_DOWN, EV_VOL_UP, EV_WAKE, EV_BACKLOG } app_event_t;

#define NIGHT_BRIGHTNESS 20   // %

typedef enum { SHOW_NONE, SHOW_CLOCK, SHOW_NOW, SHOW_DOING, SHOW_OUTCOME } shown_t;

static settings_t *s_set;
static SemaphoreHandle_t s_mtx;  // guards s_sched, s_entries, s_set
static QueueHandle_t s_events;
static sched_t s_sched;
static sched_entry_t s_entries[SCHED_MAX_ENTRIES];
static int s_n_entries;
static bool s_sched_ready;

// what the screen shows
static shown_t s_shown;
static uint16_t s_shown_entry;
static int64_t s_shown_start;
static sched_phase_t s_shown_phase;
static int64_t s_outcome_until_ms;
static bool s_night;
#define TADA_DELAY_MS 1900  // when the gift's lid flies off (ui.c build_done)
static int64_t s_tada_at_ms;  // 0: none pending
// unfinished tasks as last shown on the clock (app task only)
static sched_backlog_t s_bl[SCHED_BACKLOG_MAX];
static int s_nbl;
static volatile int s_bl_pick;
#define SCREEN_OFF_MS 30000  // no touch, button, voice or task change for this long: backlight off
static bool s_screen_off;
static esp_pm_lock_handle_t s_pm_screen;  // full CPU speed while the screen is lit (smooth animations)

static void screen_pm(bool lit)
{
    if (s_pm_screen) {
        lit ? esp_pm_lock_acquire(s_pm_screen) : esp_pm_lock_release(s_pm_screen);
    }
}
static int64_t s_last_activity_us;
// manual sleep switch: holds until the automatic window flips (e.g. "off" at 21:00 lasts until 07:00)
static int s_night_override = -1;  // -1 none, 0 forced day, 1 forced night
static bool s_night_override_auto;  // automatic value when the override was set

// outcome reported by the schedule callback (runs under s_mtx), shown by the app task
static volatile bool s_pending;
static sched_event_t s_pending_ev;

static uint16_t s_stickers[STICKER_COUNT];

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }
static void lock(void) { xSemaphoreTake(s_mtx, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_mtx); }

// Battery drain log: one sample every 10 min, last 24 h, RAM only (lost on restart). The AXP2101 has
// no battery-current ADC, so % and voltage over time is the real measure. Shown in /api/status.
#define BATT_LOG_EVERY_US (10LL * 60 * 1000000)
#define BATT_LOG_MAX      144
typedef struct {
    uint16_t minute;  // since boot
    uint16_t mv;
    uint8_t percent;
    uint8_t charging;
} batt_sample_t;
static batt_sample_t s_batt_log[BATT_LOG_MAX];
static int s_batt_n, s_batt_head;  // ring buffer: s_batt_head is the next slot
static int64_t s_batt_next_us;

static void batt_log(const axp2101_status_t *st)
{
    int64_t now = esp_timer_get_time();
    if (now < s_batt_next_us) {
        return;
    }
    s_batt_next_us = now + BATT_LOG_EVERY_US;
    batt_sample_t b = {.minute = (uint16_t)(now / 60000000), .mv = st->battery_mv,
                       .percent = (uint8_t)(st->percent < 0 ? 0 : st->percent), .charging = st->charging};
    lock();
    s_batt_log[s_batt_head] = b;
    s_batt_head = (s_batt_head + 1) % BATT_LOG_MAX;
    if (s_batt_n < BATT_LOG_MAX) {
        s_batt_n++;
    }
    unlock();
    ESP_LOGI(TAG, "battery %d%% %u mV%s", b.percent, b.mv, b.charging ? " charging" : "");
}

// ------------------------------------------------------------------ stickers (NVS blob)

static void stickers_load(void)
{
    nvs_handle_t h;
    size_t len = sizeof s_stickers;
    if (nvs_open("watch", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "stickers", s_stickers, &len) != ESP_OK || len != sizeof s_stickers) {
            memset(s_stickers, 0, sizeof s_stickers);
        }
        nvs_close(h);
    }
    uint8_t c[STICKER_COUNT];
    for (int i = 0; i < STICKER_COUNT; i++) {
        c[i] = s_stickers[i] > 255 ? 255 : s_stickers[i];
    }
    ui_set_sticker_counts(c);
}

static int stickers_award(void)
{
    int k = sticker_pick(s_stickers, STICKER_COUNT, esp_random());
    if (k < 0) {
        return 0;
    }
    if (s_stickers[k] < 0xFFFF) {
        s_stickers[k]++;
    }
    nvs_handle_t h;
    if (nvs_open("watch", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "stickers", s_stickers, sizeof s_stickers);
        nvs_commit(h);
        nvs_close(h);
    }
    uint8_t c[STICKER_COUNT];
    for (int i = 0; i < STICKER_COUNT; i++) {
        c[i] = s_stickers[i] > 255 ? 255 : s_stickers[i];
    }
    ui_set_sticker_counts(c);
    return k;
}

// ------------------------------------------------------------------ voice

static void say(bool with_time, const char *task_id, bool now)
{
    char t[32] = "", k[40] = "";
    const char *seq[2];
    int n = 0;
    if (with_time && net_time_valid()) {
        time_t tt = time(NULL);
        struct tm tm;
        localtime_r(&tt, &tm);
        if (clip_time_path(tm.tm_hour, tm.tm_min, t, sizeof t) == 0) {
            seq[n++] = t;
        }
    }
    if (task_id && clip_task_path(task_id, now, k, sizeof k) == 0) {
        seq[n++] = k;
    }
    if (n) {
        audio_play(seq, n);
    }
}

// ------------------------------------------------------------------ schedule -> screen

static void on_sched_event(const sched_event_t *ev, void *ctx)
{
    static const char *const names[] = {"DONE", "SKIPPED", "MISSED"};
    const task_info_t *t = taskdb_get(ev->task);
    ESP_LOGI(TAG, "outcome %s: %s (entry %d)", names[ev->outcome], t ? t->id : "?", ev->entry_id);
    if (ev->outcome != SCHED_OUT_DONE) {  // DONE is logged with its sticker by update_schedule()
        evlog_add(&(evlog_t){ev->scheduled, ev->at, ev->task, ev->outcome, EVLOG_NO_STICKER});
    }
    // only animate outcomes of the instance on screen (a catch-up after sleep is silent)
    if (ev->outcome == SCHED_OUT_DONE ||  // DONE always comes from the button on screen
        (ev->entry_id == s_shown_entry && ev->scheduled == s_shown_start)) {
        s_pending_ev = *ev;
        s_pending = true;
    }
}

static const char *icon_of(int task)
{
    const task_info_t *t = taskdb_get(task);
    return t ? t->icon : "moon";
}

static void show_clock_if_needed(void)
{
    if (s_shown != SHOW_CLOCK) {
        ui_show_clock();
        s_shown = SHOW_CLOCK;
    }
}

static bool in_night(const struct tm *tm)
{
    int m = tm->tm_hour * 60 + tm->tm_min, a = s_set->night_start, b = s_set->night_end;
    return a == b ? false : (a < b ? (m >= a && m < b) : (m >= a || m < b));
}

static void set_night(bool night)
{
    if (night != s_night) {
        s_night = night;
        ui_set_night(night);
        if (!s_screen_off) {
            ui_set_brightness(night ? NIGHT_BRIGHTNESS : s_set->brightness);
        }
        ESP_LOGI(TAG, "sleep mode %s", night ? "on" : "off");
    }
}

// ------------------------------------------------------------------ screen off (battery)

static void note_activity(void)
{
    s_last_activity_us = esp_timer_get_time();
    if (s_screen_off) {
        s_screen_off = false;
        screen_pm(true);
        ui_set_screen_off(false);
        ui_set_brightness(s_night ? NIGHT_BRIGHTNESS : s_set->brightness);
        ESP_LOGI(TAG, "screen on");
    }
}

// a task on screen (NOW / DOING / its outcome) keeps the screen lit
static void update_screen_power(void)
{
    if (s_shown != SHOW_CLOCK || audio_busy()) {
        note_activity();
        return;
    }
    uint32_t idle = ui_inactive_ms();
    uint32_t since = (uint32_t)((esp_timer_get_time() - s_last_activity_us) / 1000);
    if (since < idle) {
        idle = since;
    }
    if (!s_screen_off && idle >= SCREEN_OFF_MS) {
        s_screen_off = true;
        ui_set_screen_off(true);
        screen_pm(false);
        ESP_LOGI(TAG, "screen off");
    }
}

static void apply_night(bool automatic)
{
    if (s_night_override >= 0 && automatic != s_night_override_auto) {
        s_night_override = -1;  // the schedule moved on: back to automatic
    }
    set_night(s_night_override >= 0 ? s_night_override : automatic);
}

static bool night_auto_now(void)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    return net_time_valid() && in_night(&tm);
}

static void update_schedule(void)
{
    time_t now = time(NULL);
    if (!net_time_valid()) {
        show_clock_if_needed();
        return;
    }
    struct tm tm;
    localtime_r(&now, &tm);
    apply_night(in_night(&tm));

    sched_view_t v;
    lock();
    if (!s_sched_ready) {
        sched_init(&s_sched, now, on_sched_event, NULL);
        sched_set_entries(&s_sched, s_entries, s_n_entries);
        s_sched_ready = true;
    }
    sched_tick(&s_sched, now);
    sched_view(&s_sched, now, &v);
    sched_backlog_t bl[SCHED_BACKLOG_MAX];
    int nbl = sched_get_backlog(&s_sched, bl, SCHED_BACKLOG_MAX);
    unlock();

    bool bl_changed = nbl != s_nbl;
    for (int i = 0; i < nbl && !bl_changed; i++) {
        bl_changed = bl[i].entry_id != s_bl[i].entry_id || bl[i].start != s_bl[i].start;
    }
    if (bl_changed) {
        const char *icons[SCHED_BACKLOG_MAX];
        for (int i = 0; i < nbl; i++) {
            s_bl[i] = bl[i];
            icons[i] = icon_of(bl[i].task);
        }
        s_nbl = nbl;
        ui_set_backlog(icons, nbl);
        ESP_LOGI(TAG, "unfinished tasks: %d", nbl);
    }

    if (s_pending) {
        s_pending = false;
        sched_outcome_t o = s_pending_ev.outcome;
        if (o == SCHED_OUT_DONE) {
            int k = stickers_award();
            evlog_add(&(evlog_t){s_pending_ev.scheduled, s_pending_ev.at, s_pending_ev.task, SCHED_OUT_DONE, k});
            ui_show_done(k);
            s_outcome_until_ms = now_ms() + 8000;
            s_tada_at_ms = now_ms() + TADA_DELAY_MS;
        } else if (o == SCHED_OUT_SKIPPED) {
            ui_show_skipped();
            s_outcome_until_ms = now_ms() + 3000;
        } else {
            ui_show_missed(icon_of(s_pending_ev.task));
            s_outcome_until_ms = now_ms() + 4000;
        }
        s_shown = SHOW_OUTCOME;
        s_shown_entry = 0;
        return;
    }
    if (s_shown == SHOW_OUTCOME) {
        if (now_ms() < s_outcome_until_ms) {
            return;
        }
        s_shown = SHOW_NONE;
    }

    bool changed = v.phase != s_shown_phase || v.entry_id != s_shown_entry || v.start != s_shown_start ||
                   s_shown == SHOW_NONE;
    if (changed) {
        note_activity();  // a new phase (soon / now / ...) lights the screen
        s_shown_phase = v.phase;
        s_shown_entry = v.phase == SCHED_IDLE ? 0 : v.entry_id;
        s_shown_start = v.start;
        switch (v.phase) {
        case SCHED_IDLE:
            ui_set_soon(NULL);
            show_clock_if_needed();
            break;
        case SCHED_SOON:
            show_clock_if_needed();
            ui_set_soon(icon_of(v.task));
            break;
        case SCHED_NOW:
            ui_set_soon(NULL);
            ui_show_now(icon_of(v.task));
            s_shown = SHOW_NOW;
            break;
        case SCHED_DOING:
            ui_set_soon(NULL);
            ui_show_doing(icon_of(v.task), (int)(v.phase_end - v.phase_begin));
            s_shown = SHOW_DOING;
            break;
        }
    }
    if (v.phase == SCHED_DOING) {
        ui_update_doing((int)(v.phase_end - now));
    }
}

static void handle_event(app_event_t ev)
{
    note_activity();
    time_t now = time(NULL);
    sched_view_t v = {0};
    lock();
    if (s_sched_ready) {
        sched_view(&s_sched, now, &v);
    }
    const task_info_t *t = taskdb_get(v.task);
    switch (ev) {
    case EV_WAKE:  // the touch only lit the screen
        unlock();
        break;
    case EV_TAP_CLOCK:  // screen taps no longer speak (accidental taps at night / when picking the watch up)
        unlock();
        return;
    case EV_PWR_SHORT:  // short press on the power button: time, plus "soon ..." / "now ..." for the current task
        unlock();
        say(true, (v.phase == SCHED_SOON || v.phase == SCHED_NOW) && t ? t->id : NULL, v.phase == SCHED_NOW);
        return;
    case EV_NIGHT_TOGGLE: {
        unlock();
        bool automatic = night_auto_now();
        s_night_override = !s_night;
        s_night_override_auto = automatic;
        set_night(s_night_override);
        return;
    }
    case EV_VOL_DOWN:
    case EV_VOL_UP: {
        int vol = s_set->volume + (ev == EV_VOL_UP ? 10 : -10);
        s_set->volume = vol < 30 ? 30 : (vol > 100 ? 100 : vol);
        settings_save(s_set);
        unlock();
        audio_set_volume(s_set->volume);
        say(true, NULL, false);  // hear the new level
        ESP_LOGI(TAG, "volume %d", s_set->volume);
        return;
    }
    case EV_TAP_NOW:
        if (s_sched_ready && (v.phase == SCHED_NOW || v.phase == SCHED_SOON)) {  // SOON: doing it early
            sched_start_doing(&s_sched, now);
        }
        unlock();  // silent: the power button is the only way to make her speak
        break;
    case EV_BACKLOG: {  // tap on an unfinished task: straight to DOING
        int i = s_bl_pick;
        if (s_sched_ready && i >= 0 && i < s_nbl) {
            sched_start_backlog(&s_sched, now, s_bl[i].entry_id, s_bl[i].start);
        }
        unlock();
        break;
    }
    case EV_DONE:
    case EV_SKIP:
        if (s_sched_ready) {
            sched_finish(&s_sched, now, ev == EV_DONE);
        }
        unlock();
        break;
    }
    update_schedule();  // show the result right away
}

static void post(app_event_t ev) { xQueueSend(s_events, &ev, 0); }
static void cb_clock(void) { post(EV_TAP_CLOCK); }
static void cb_now(void) { post(EV_TAP_NOW); }
static void cb_done(void) { post(EV_DONE); }
static void cb_skip(void) { post(EV_SKIP); }
static void cb_night(void) { post(EV_NIGHT_TOGGLE); }
static void cb_volume(int delta) { post(delta < 0 ? EV_VOL_DOWN : EV_VOL_UP); }
static void cb_wake(void) { post(EV_WAKE); }
static void cb_backlog(int i)
{
    s_bl_pick = i;
    post(EV_BACKLOG);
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
        board_button_t btn = board_poll_buttons();
        if (btn == BTN_BOOT_LONG) {
            request_setup_and_restart();
        } else if (btn == BTN_PWR_SHORT) {
            handle_event(EV_PWR_SHORT);
        } else if (btn == BTN_PWR_DOUBLE) {  // parent: Wi-Fi on for 10 min so watch.local works
            net_wifi_on_for_parent();
            const char *ok[] = {"sfx/tada.mp3"};
            audio_play(ok, 1);
        }
        app_event_t ev;
        while (xQueueReceive(s_events, &ev, 0)) {
            handle_event(ev);
        }
        if (tick % 5 == 0) {  // 250 ms: digits
            time_t now = time(NULL);
            struct tm tm;
            localtime_r(&now, &tm);
            ui_update_clock(net_time_valid(), tm.tm_hour, tm.tm_min);
        }
        if (tick % 20 == 0) {  // 1 s: schedule
            update_schedule();
        }
        if (s_tada_at_ms && now_ms() >= s_tada_at_ms) {
            s_tada_at_ms = 0;
            const char *tada[] = {"sfx/tada.mp3"};
            audio_play(tada, 1);
        }
        ui_set_speaking(audio_busy(), audio_level());
        if (tick % 5 == 0) {
            update_screen_power();
        }
        if (tick % 200 == 0) {  // 10 s: battery
            axp2101_status_t st;
            if (board_battery(&st)) {
                ui_update_battery(st.percent, st.charging);
                batt_log(&st);
            }
        }
        tick++;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void app_start(settings_t *settings)
{
    s_set = settings;
    s_last_activity_us = esp_timer_get_time();
    s_mtx = xSemaphoreCreateMutex();
    s_events = xQueueCreate(8, sizeof(app_event_t));
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "screen", &s_pm_screen) == ESP_OK) {
        esp_pm_lock_acquire(s_pm_screen);  // the screen starts lit
    }
    taskdb_load();
    s_n_entries = sched_store_load(s_entries, SCHED_MAX_ENTRIES);
    ui_callbacks_t cb = {.on_clock_tap = cb_clock, .on_now_tap = cb_now, .on_done = cb_done, .on_skip = cb_skip,
                         .on_night_toggle = cb_night, .on_volume = cb_volume, .on_wake = cb_wake, .on_backlog = cb_backlog};
    ui_init(&cb);
    stickers_load();
    evlog_load();
    show_clock_if_needed();
    xTaskCreatePinnedToCore(app_task, "app", 6144, NULL, 4, NULL, 0);
}

// ------------------------------------------------------------------ web API side

int app_get_entries(sched_entry_t *out, int max)
{
    lock();
    int n = s_n_entries < max ? s_n_entries : max;
    memcpy(out, s_entries, n * sizeof *out);
    unlock();
    return n;
}

bool app_set_entries(const sched_entry_t *e, int n)
{
    if (n < 0 || n > SCHED_MAX_ENTRIES) {
        return false;
    }
    lock();
    memcpy(s_entries, e, n * sizeof *e);
    s_n_entries = n;
    if (s_sched_ready) {
        sched_set_entries(&s_sched, s_entries, s_n_entries);
    }
    bool ok = sched_store_save(s_entries, s_n_entries);
    unlock();
    return ok;
}

void app_status_json(cJSON *o)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char buf[24];
    strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    cJSON_AddStringToObject(o, "time", buf);
    cJSON_AddBoolToObject(o, "time_valid", net_time_valid());
    axp2101_status_t st;
    if (board_battery(&st)) {
        cJSON_AddNumberToObject(o, "battery", st.percent);
        cJSON_AddBoolToObject(o, "charging", st.charging);
    }
    sched_view_t v = {0};
    lock();
    if (s_sched_ready) {
        sched_view(&s_sched, now, &v);
    }
    unlock();
    static const char *const ph[] = {"idle", "soon", "now", "doing"};
    cJSON_AddStringToObject(o, "phase", ph[v.phase]);
    // [[minutes since boot, %, mV, charging], ...] oldest first
    cJSON *bl = cJSON_AddArrayToObject(o, "battery_log");
    lock();
    for (int i = 0; i < s_batt_n; i++) {
        const batt_sample_t *b = &s_batt_log[(s_batt_head - s_batt_n + i + BATT_LOG_MAX) % BATT_LOG_MAX];
        int row[4] = {b->minute, b->percent, b->mv, b->charging};
        cJSON_AddItemToArray(bl, cJSON_CreateIntArray(row, 4));
    }
    unlock();
    const task_info_t *t = taskdb_get(v.task);
    if (v.phase != SCHED_IDLE && t) {
        cJSON_AddStringToObject(o, "task", t->id);
    }
    int total = 0;
    for (int i = 0; i < STICKER_COUNT; i++) {
        total += s_stickers[i];
    }
    cJSON_AddNumberToObject(o, "stickers", total);
}

void app_get_settings(settings_t *out)
{
    lock();
    *out = *s_set;
    unlock();
}

bool app_set_settings(const settings_t *s)
{
    lock();
    bool vol = s->volume != s_set->volume, bright = s->brightness != s_set->brightness;
    *s_set = *s;
    bool ok = settings_save(s_set);
    unlock();
    if (vol) {
        audio_set_volume(s->volume);
    }
    if (bright && !s_night && !s_screen_off) {
        ui_set_brightness(s->brightness);
    }
    return ok;
}

void app_preview(const char *task_id, int kind)
{
    if (kind == 0) {
        say(true, NULL, false);
    } else if (taskdb_find(task_id) >= 0) {
        say(false, task_id, kind == 2);
    }
}

void app_sticker_counts(uint16_t out[STICKER_COUNT])
{
    lock();
    memcpy(out, s_stickers, sizeof s_stickers);
    unlock();
}
