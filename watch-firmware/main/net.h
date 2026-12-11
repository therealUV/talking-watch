// Wi-Fi: first-boot captive setup ("Watch-Setup" AP), then home Wi-Fi + SNTP + mDNS (watch.local).
#pragma once
#include <stdbool.h>

#include "esp_http_server.h"

typedef enum { NET_SETUP_AP = 0, NET_CONNECTING, NET_CONNECTED, NET_OFFLINE } net_state_t;

#define TZ_ISRAEL "IST-2IDT,M3.4.4/26,M10.5.0"  // matches tzdata Asia/Jerusalem footer

// force_setup: start the setup AP even if Wi-Fi credentials exist (BOOT held 5 s).
void net_start(bool force_setup);
net_state_t net_state(void);
bool net_time_valid(void);
bool net_has_credentials(void);

// Battery: the radio is off except for a short clock sync every 30 min. This turns it on for 10 min
// so the parent page (watch.local) can be used. No-op in the setup portal.
void net_wifi_on_for_parent(void);
bool net_radio_on(void);

// Hook for the parent web page: called once the station HTTP server is up.
typedef void (*net_http_ready_cb_t)(httpd_handle_t server);
void net_set_http_ready_cb(net_http_ready_cb_t cb);
