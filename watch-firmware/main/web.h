// Parent web page + JSON API on the home network (http://watch.local). PIN-protected.
#pragma once
#include "esp_http_server.h"

void web_register(httpd_handle_t server);
