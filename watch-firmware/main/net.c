#include "net.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "cJSON.h"
#include "dns_server.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"
#include "settings.h"

static const char *TAG = "net";

#define SETUP_SSID "Watch-Setup"

extern const char setup_page_start[] asm("_binary_setup_page_html_start");
extern const char setup_page_end[] asm("_binary_setup_page_html_end");

static volatile net_state_t s_state = NET_OFFLINE;
static volatile bool s_time_ok;
static httpd_handle_t s_httpd;
static net_http_ready_cb_t s_http_cb;
static int s_retries;
static esp_timer_handle_t s_reconnect;

static void reconnect_cb(void *arg) { esp_wifi_connect(); }

net_state_t net_state(void) { return s_state; }
void net_set_http_ready_cb(net_http_ready_cb_t cb) { s_http_cb = cb; }

bool net_time_valid(void)
{
    return s_time_ok || time(NULL) > 1735689600;  // after 2025-01-01: clock was set at some point
}

bool net_has_credentials(void)
{
    wifi_config_t cfg = {0};
    return esp_wifi_get_config(WIFI_IF_STA, &cfg) == ESP_OK && cfg.sta.ssid[0] != 0;
}

// ---------------------------------------------------------------- setup portal

static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') {
            *o++ = ' ';
        } else if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char hex[3] = {s[1], s[2], 0};
            *o++ = (char)strtol(hex, NULL, 16);
            s += 2;
        } else {
            *o++ = *s;
        }
    }
    *o = 0;
}

static bool form_value(const char *body, const char *key, char *out, size_t len)
{
    if (httpd_query_key_value(body, key, out, len) != ESP_OK) {
        return false;
    }
    url_decode(out);
    return true;
}

static esp_err_t page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, setup_page_start, setup_page_end - setup_page_start - 1);
}

static esp_err_t scan_get(httpd_req_t *req)
{
    wifi_scan_config_t sc = {.show_hidden = false};
    esp_wifi_scan_start(&sc, true);
    uint16_t n = 20;
    wifi_ap_record_t *recs = calloc(n, sizeof *recs);
    esp_wifi_scan_get_ap_records(&n, recs);
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        if (!recs[i].ssid[0]) {
            continue;
        }
        bool dup = false;  // same SSID from several access points
        for (int j = 0; j < i; j++) {
            dup |= strcmp((char *)recs[j].ssid, (char *)recs[i].ssid) == 0;
        }
        if (dup) {
            continue;
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", (char *)recs[i].ssid);
        cJSON_AddNumberToObject(o, "rssi", recs[i].rssi);
        cJSON_AddBoolToObject(o, "open", recs[i].authmode == WIFI_AUTH_OPEN);
        cJSON_AddItemToArray(arr, o);
    }
    free(recs);
    char *json = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_sendstr(req, json);
    free(json);
    return r;
}

static void restart_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

static esp_err_t save_post(httpd_req_t *req)
{
    char body[256];
    int len = httpd_req_recv(req, body, sizeof body - 1);
    if (len <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty");
    }
    body[len] = 0;
    char ssid[33] = "", pass[65] = "", pin[8] = "";
    form_value(body, "ssid", ssid, sizeof ssid);
    form_value(body, "pass", pass, sizeof pass);
    form_value(body, "pin", pin, sizeof pin);
    bool pin_ok = strlen(pin) == 4 && isdigit((unsigned char)pin[0]) && isdigit((unsigned char)pin[1]) &&
                  isdigit((unsigned char)pin[2]) && isdigit((unsigned char)pin[3]);
    if (!ssid[0] || !pin_ok) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing network or 4-digit PIN");
    }
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof cfg.sta.ssid);
    strlcpy((char *)cfg.sta.password, pass, sizeof cfg.sta.password);
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    settings_t st;
    settings_load(&st);
    strlcpy(st.pin, pin, sizeof st.pin);
    settings_save(&st);
    ESP_LOGI(TAG, "saved Wi-Fi '%s', restarting", ssid);
    httpd_resp_sendstr(req, "ok");
    xTaskCreate(restart_task, "restart", 2048, NULL, 5, NULL);
    return ESP_OK;
}

// Any unknown URL (phones probe e.g. /generate_204, /hotspot-detect.html) -> redirect to the page
static esp_err_t redirect_404(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, "Redirect", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void start_setup_ap(void)
{
    s_state = NET_SETUP_AP;
    esp_netif_create_default_wifi_ap();
    wifi_config_t ap = {
        .ap = {.ssid = SETUP_SSID, .ssid_len = sizeof(SETUP_SSID) - 1, .channel = 6, .max_connection = 2,
               .authmode = WIFI_AUTH_OPEN},
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));  // STA side is used for scanning only
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.max_open_sockets = 7;
    hc.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&s_httpd, &hc));
    httpd_uri_t u1 = {.uri = "/", .method = HTTP_GET, .handler = page_get};
    httpd_uri_t u2 = {.uri = "/scan", .method = HTTP_GET, .handler = scan_get};
    httpd_uri_t u3 = {.uri = "/save", .method = HTTP_POST, .handler = save_post};
    httpd_register_uri_handler(s_httpd, &u1);
    httpd_register_uri_handler(s_httpd, &u2);
    httpd_register_uri_handler(s_httpd, &u3);
    httpd_register_err_handler(s_httpd, HTTPD_404_NOT_FOUND, redirect_404);

    dns_server_config_t dns = DNS_SERVER_CONFIG_SINGLE("*", "WIFI_AP_DEF");
    start_dns_server(&dns);
    ESP_LOGI(TAG, "setup AP '%s' up at http://192.168.4.1", SETUP_SSID);
}

// ---------------------------------------------------------------- station

static void time_synced(struct timeval *tv)
{
    s_time_ok = true;
    time_t now = tv->tv_sec;
    struct tm tm;
    localtime_r(&now, &tm);
    ESP_LOGI(TAG, "time synced: %04d-%02d-%02d %02d:%02d:%02d (Israel)", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

static void on_connected(void)
{
    static bool once;
    if (once) {
        return;
    }
    once = true;
    esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sc.sync_cb = time_synced;
    esp_netif_sntp_init(&sc);

    mdns_init();
    mdns_hostname_set("watch");
    mdns_instance_name_set("Talking watch");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);

    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.stack_size = 8192;
    hc.max_uri_handlers = 24;
    hc.max_open_sockets = 7;
    hc.lru_purge_enable = true;
    hc.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_httpd, &hc) == ESP_OK && s_http_cb) {
        s_http_cb(s_httpd);
    }
    ESP_LOGI(TAG, "parent page: http://watch.local");
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_state == NET_SETUP_AP) {
            return;
        }
        s_state = NET_CONNECTING;
        int delay_ms = s_retries < 5 ? 2000 : 30000;  // back off; the clock keeps running offline
        s_retries++;
        esp_timer_stop(s_reconnect);
        esp_timer_start_once(s_reconnect, (uint64_t)delay_ms * 1000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        ESP_LOGI(TAG, "connected, IP " IPSTR, IP2STR(&ev->ip_info.ip));
        s_retries = 0;
        s_state = NET_CONNECTED;
        on_connected();
    }
}

void net_start(bool force_setup)
{
    setenv("TZ", TZ_ISRAEL, 1);
    tzset();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wc));
    esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));

    esp_timer_create_args_t ta = {.callback = reconnect_cb, .name = "wifi_retry"};
    ESP_ERROR_CHECK(esp_timer_create(&ta, &s_reconnect));

    if (force_setup || !net_has_credentials()) {
        start_setup_ap();
        return;
    }
    s_state = NET_CONNECTING;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    ESP_ERROR_CHECK(esp_wifi_start());
}
