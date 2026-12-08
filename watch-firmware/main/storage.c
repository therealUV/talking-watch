#include "storage.h"

#include "esp_littlefs.h"
#include "esp_log.h"

static const char *TAG = "storage";

esp_err_t storage_mount(void)
{
    esp_vfs_littlefs_conf_t conf = {
        .base_path = FS_ROOT,
        .partition_label = "storage",
        .format_if_mount_failed = false,  // never wipe the audio because of a glitch
        .dont_mount = false,
    };
    esp_err_t err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mount failed: %s (flash the filesystem: idf.py flash)", esp_err_to_name(err));
        return err;
    }
    size_t total = 0, used = 0;
    esp_littlefs_info(conf.partition_label, &total, &used);
    ESP_LOGI(TAG, "LittleFS mounted at %s: %u KB used of %u KB", FS_ROOT, (unsigned)(used / 1024),
             (unsigned)(total / 1024));
    return ESP_OK;
}
