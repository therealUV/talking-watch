#include "web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "cJSON.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "eventlog.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "sched_store.h"
#include "storage.h"
#include "taskdb.h"

static const char *TAG = "web";

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

// ------------------------------------------------------------------ auth: PIN -> session token

#define TOKEN_TTL_US (12LL * 3600 * 1000000)
static char s_token[33];
static int64_t s_token_expires;
static int s_fails;
static int64_t s_locked_until;

static bool authed(httpd_req_t *req)
{
    char tok[40];
    if (s_token[0] && esp_timer_get_time() < s_token_expires &&
        httpd_req_get_hdr_value_str(req, "X-Token", tok, sizeof tok) == ESP_OK && strcmp(tok, s_token) == 0) {
        return true;
    }
    httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "login");
    return false;
}

static char *recv_body(httpd_req_t *req, int max)
{
    if (req->content_len <= 0 || req->content_len > max) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad length");
        return NULL;
    }
    char *buf = malloc(req->content_len + 1);
    int got = 0;
    while (buf && got < req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - got);
        if (r <= 0) {
            free(buf);
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "recv");
            return NULL;
        }
        got += r;
    }
    if (buf) {
        buf[got] = 0;
    }
    return buf;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *o)
{
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_sendstr(req, s ? s : "{}");
    free(s);
    return r;
}

static esp_err_t login_post(httpd_req_t *req)
{
    int64_t now = esp_timer_get_time();
    if (now < s_locked_until) {
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "locked");
    }
    char *body = recv_body(req, 128);
    if (!body) {
        return ESP_OK;
    }
    cJSON *o = cJSON_Parse(body);
    free(body);
    const char *pin = cJSON_GetStringValue(cJSON_GetObjectItem(o, "pin"));
    settings_t st;
    app_get_settings(&st);
    bool ok = pin && st.pin[0] && strcmp(pin, st.pin) == 0;
    cJSON_Delete(o);
    if (!ok) {
        if (++s_fails >= 5) {  // 5 wrong PINs: 60 s lockout
            s_fails = 0;
            s_locked_until = now + 60LL * 1000000;
        }
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "wrong pin");
    }
    s_fails = 0;
    uint8_t r[16];
    esp_fill_random(r, sizeof r);
    for (int i = 0; i < 16; i++) {
        sprintf(s_token + 2 * i, "%02x", r[i]);
    }
    s_token_expires = now + TOKEN_TTL_US;
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "token", s_token);
    return send_json(req, out);
}

// ------------------------------------------------------------------ pages

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start - 1);
}

// task pictures for the parent page: /icons/<name>.svg from LittleFS (same art as the watch)
static esp_err_t icon_get(httpd_req_t *req)
{
    // /icons/<name>.svg or /stickers/<name>.svg -> /fs/www/<dir>/<name>.svg
    const char *dir = strncmp(req->uri, "/icons/", 7) == 0 ? "icons" : "stickers";
    const char *name = req->uri + strlen(dir) + 2;
    if (strlen(name) > 40 || strstr(name, "..") || strchr(name, '/') || strchr(name, '?')) {
        return httpd_resp_send_404(req);
    }
    char path[96];
    snprintf(path, sizeof path, FS_ROOT "/www/%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return httpd_resp_send_404(req);
    }
    httpd_resp_set_type(req, "image/svg+xml");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) {
            break;
        }
    }
    fclose(f);
    return httpd_resp_send_chunk(req, NULL, 0);
}

// ------------------------------------------------------------------ API

static esp_err_t tasks_get(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < taskdb_count(); i++) {
        const task_info_t *t = taskdb_get(i);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", t->id);
        cJSON_AddStringToObject(o, "he", t->he);
        cJSON_AddStringToObject(o, "icon", t->icon);
        cJSON_AddNumberToObject(o, "duration", t->default_duration_min);
        cJSON_AddItemToArray(arr, o);
    }
    return send_json(req, arr);
}

static esp_err_t schedule_get(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    sched_entry_t e[SCHED_MAX_ENTRIES];
    int n = app_get_entries(e, SCHED_MAX_ENTRIES);
    char *s = sched_store_format(e, n);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_sendstr(req, s ? s : "{}");
    free(s);
    return r;
}

static esp_err_t schedule_post(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    char *body = recv_body(req, 8192);
    if (!body) {
        return ESP_OK;
    }
    sched_entry_t *e = malloc(sizeof(sched_entry_t) * SCHED_MAX_ENTRIES);
    char err[64] = "";
    int n = e ? sched_store_parse(body, e, SCHED_MAX_ENTRIES, err, sizeof err) : -1;
    free(body);
    if (n < 0) {
        free(e);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, err);
    }
    bool ok = app_set_entries(e, n);
    free(e);
    ESP_LOGI(TAG, "schedule saved: %d entries", n);
    return ok ? httpd_resp_sendstr(req, "{\"ok\":true}") : httpd_resp_send_500(req);
}

static esp_err_t status_get(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    cJSON *o = cJSON_CreateObject();
    app_status_json(o);
    return send_json(req, o);
}

static void hhmm(char *buf, int minutes) { sprintf(buf, "%02d:%02d", minutes / 60 % 24, minutes % 60); }

static int parse_hhmm(const char *s, int def)
{
    int h, m;
    return s && sscanf(s, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60 ? h * 60 + m : def;
}

static esp_err_t settings_get(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    settings_t s;
    app_get_settings(&s);
    char a[12], b[12];
    hhmm(a, s.night_start);
    hhmm(b, s.night_end);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "volume", s.volume);
    cJSON_AddNumberToObject(o, "brightness", s.brightness);
    cJSON_AddNumberToObject(o, "dim", s.dim_delay_s);
    cJSON_AddStringToObject(o, "night_start", a);
    cJSON_AddStringToObject(o, "night_end", b);
    return send_json(req, o);
}

static int clampi(cJSON *o, const char *k, int def, int lo, int hi)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    if (!cJSON_IsNumber(v)) {
        return def;
    }
    return v->valueint < lo ? lo : (v->valueint > hi ? hi : v->valueint);
}

static esp_err_t settings_post(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    char *body = recv_body(req, 512);
    if (!body) {
        return ESP_OK;
    }
    cJSON *o = cJSON_Parse(body);
    free(body);
    if (!o) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
    }
    settings_t s;
    app_get_settings(&s);
    s.volume = clampi(o, "volume", s.volume, 0, 100);
    s.brightness = clampi(o, "brightness", s.brightness, 5, 100);
    s.dim_delay_s = clampi(o, "dim", s.dim_delay_s, 5, 120);
    s.night_start = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(o, "night_start")), s.night_start);
    s.night_end = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(o, "night_end")), s.night_end);
    const char *pin = cJSON_GetStringValue(cJSON_GetObjectItem(o, "new_pin"));
    if (pin && *pin) {
        bool digits = strlen(pin) == 4;
        for (int i = 0; digits && i < 4; i++) {
            digits = pin[i] >= '0' && pin[i] <= '9';
        }
        if (!digits) {
            cJSON_Delete(o);
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "pin must be 4 digits");
        }
        memcpy(s.pin, pin, 5);
    }
    cJSON_Delete(o);
    return app_set_settings(&s) ? httpd_resp_sendstr(req, "{\"ok\":true}") : httpd_resp_send_500(req);
}

// POST {"task":"bath","kind":"soon"|"now"|"time"}: the parent hears what the child will hear
static esp_err_t preview_post(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    char *body = recv_body(req, 128);
    if (!body) {
        return ESP_OK;
    }
    cJSON *o = cJSON_Parse(body);
    free(body);
    const char *task = cJSON_GetStringValue(cJSON_GetObjectItem(o, "task"));
    const char *kind = cJSON_GetStringValue(cJSON_GetObjectItem(o, "kind"));
    int k = kind && !strcmp(kind, "soon") ? 1 : (kind && !strcmp(kind, "now") ? 2 : 0);
    app_preview(task, k);
    cJSON_Delete(o);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

// history newest first + sticker collection
static esp_err_t log_get(httpd_req_t *req)
{
    if (!authed(req)) {
        return ESP_OK;
    }
    evlog_t *e = malloc(sizeof(evlog_t) * EVLOG_MAX);
    int n = e ? evlog_get(e, EVLOG_MAX) : 0;
    static const char *const out_names[] = {"done", "skipped", "missed"};
    cJSON *root = cJSON_CreateObject();
    // the page words outcomes and "her/his stickers" to match the edition
#if CONFIG_WATCH_EDITION_BOY
    cJSON_AddStringToObject(root, "edition", "boy");
#else
    cJSON_AddStringToObject(root, "edition", "girl");
#endif
    cJSON *arr = cJSON_AddArrayToObject(root, "events");
    for (int i = 0; i < n; i++) {
        const task_info_t *t = taskdb_get(e[i].task);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "scheduled", (double)e[i].scheduled);
        cJSON_AddNumberToObject(o, "at", (double)e[i].at);
        cJSON_AddStringToObject(o, "task", t ? t->id : "?");
        cJSON_AddStringToObject(o, "outcome", e[i].outcome < 3 ? out_names[e[i].outcome] : "?");
        if (e[i].sticker < STICKER_COUNT) {
            cJSON_AddStringToObject(o, "sticker", STICKER_NAMES[e[i].sticker]);
        }
        cJSON_AddItemToArray(arr, o);
    }
    free(e);
    uint16_t counts[STICKER_COUNT];
    app_sticker_counts(counts);
    cJSON *st = cJSON_AddArrayToObject(root, "stickers");
    for (int i = 0; i < STICKER_COUNT; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", STICKER_NAMES[i]);
        cJSON_AddNumberToObject(o, "count", counts[i]);
        cJSON_AddItemToArray(st, o);
    }
    return send_json(req, root);
}

void web_register(httpd_handle_t server)
{
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_get},
        {.uri = "/icons/*", .method = HTTP_GET, .handler = icon_get},
        {.uri = "/stickers/*", .method = HTTP_GET, .handler = icon_get},
        {.uri = "/api/log", .method = HTTP_GET, .handler = log_get},
        {.uri = "/api/login", .method = HTTP_POST, .handler = login_post},
        {.uri = "/api/tasks", .method = HTTP_GET, .handler = tasks_get},
        {.uri = "/api/schedule", .method = HTTP_GET, .handler = schedule_get},
        {.uri = "/api/schedule", .method = HTTP_POST, .handler = schedule_post},
        {.uri = "/api/status", .method = HTTP_GET, .handler = status_get},
        {.uri = "/api/settings", .method = HTTP_GET, .handler = settings_get},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = settings_post},
        {.uri = "/api/preview", .method = HTTP_POST, .handler = preview_post},
    };
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        httpd_register_uri_handler(server, &uris[i]);
    }
}
