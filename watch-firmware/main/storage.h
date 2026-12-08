// LittleFS on the "storage" partition, mounted at /fs (audio/, img/, www/, data/).
#pragma once
#include "esp_err.h"

#define FS_ROOT "/fs"

esp_err_t storage_mount(void);
