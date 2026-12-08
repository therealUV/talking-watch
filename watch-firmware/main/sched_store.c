#include "sched_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "nvs.h"
#include "storage.h"
#include "taskdb.h"

static const char *TAG = "sched_store";

static int num(cJSON *o, const char *k, int def)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    return cJSON_IsNumber(v) ? v->valueint : def;
}

int sched_store_parse(const char *json, sched_entry_t *out, int max, char *err, int err_len)
{
    cJSON *root = cJSON_Parse(json);
    int n = 0;
    cJSON *arr = cJSON_GetObjectItem(root, "entries");
    if (!root || !cJSON_IsArray(arr)) {
        snprintf(err, err_len, "bad json");
        cJSON_Delete(root);
        return -1;
    }
    if (num(root, "version", 0) != SCHED_STORE_VERSION) {
        snprintf(err, err_len, "unsupported version");
        cJSON_Delete(root);
        return -1;
    }
    cJSON *it;
    cJSON_ArrayForEach(it, arr)
    {
        if (n >= max) {
            snprintf(err, err_len, "too many entries (max %d)", max);
            cJSON_Delete(root);
            return -1;
        }
        const char *task = cJSON_GetStringValue(cJSON_GetObjectItem(it, "task"));
        const char *time = cJSON_GetStringValue(cJSON_GetObjectItem(it, "time"));
        int hh = -1, mm = -1;
        if (!time || sscanf(time, "%d:%d", &hh, &mm) != 2) {
            snprintf(err, err_len, "entry %d: bad time", n + 1);
            cJSON_Delete(root);
            return -1;
        }
        int ti = taskdb_find(task);
        sched_entry_t e = {
            .id = num(it, "id", n + 1),
            .task = ti < 0 ? 255 : ti,
            .hour = hh,
            .minute = mm,
            .days = num(it, "days", SCHED_DAYS_ALL),
            .warn_min = num(it, "warn", 10),
            .duration_min = num(it, "duration", 3),
            .expire_min = num(it, "expire", 30),
            .enabled = !cJSON_IsFalse(cJSON_GetObjectItem(it, "enabled")),
        };
        if (ti < 0 || hh < 0 || hh > 23 || mm < 0 || mm > 59 || !sched_entry_valid(&e, taskdb_count())) {
            snprintf(err, err_len, "entry %d: invalid values", n + 1);
            cJSON_Delete(root);
            return -1;
        }
        for (int k = 0; k < n; k++) {
            if (out[k].id == e.id) {
                snprintf(err, err_len, "duplicate id %d", e.id);
                cJSON_Delete(root);
                return -1;
            }
        }
        out[n++] = e;
    }
    cJSON_Delete(root);
    return n;
}

char *sched_store_format(const sched_entry_t *e, int n)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "version", SCHED_STORE_VERSION);
    cJSON *arr = cJSON_AddArrayToObject(root, "entries");
    for (int i = 0; i < n; i++) {
        const task_info_t *t = taskdb_get(e[i].task);
        if (!t) {
            continue;
        }
        cJSON *o = cJSON_CreateObject();
        char time[12];
        snprintf(time, sizeof time, "%02d:%02d", e[i].hour, e[i].minute);
        cJSON_AddNumberToObject(o, "id", e[i].id);
        cJSON_AddStringToObject(o, "task", t->id);
        cJSON_AddStringToObject(o, "time", time);
        cJSON_AddNumberToObject(o, "days", e[i].days);
        cJSON_AddNumberToObject(o, "warn", e[i].warn_min);
        cJSON_AddNumberToObject(o, "duration", e[i].duration_min);
        cJSON_AddNumberToObject(o, "expire", e[i].expire_min);
        cJSON_AddBoolToObject(o, "enabled", e[i].enabled);
        cJSON_AddItemToArray(arr, o);
    }
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

// Stored in NVS (key "schedule", JSON text) rather than LittleFS: reflashing the filesystem image
// (new voice clips / pictures) must never erase the parent's schedule. NVS writes are atomic.
int sched_store_load(sched_entry_t *out, int max)
{
    nvs_handle_t h;
    size_t len = 0;
    int n = 0;
    bool opened = nvs_open("watch", NVS_READONLY, &h) == ESP_OK;
    if (opened && nvs_get_blob(h, "schedule", NULL, &len) == ESP_OK && len > 0) {
        char *buf = malloc(len + 1);
        if (buf && nvs_get_blob(h, "schedule", buf, &len) == ESP_OK) {
            buf[len] = 0;
            char err[48];
            n = sched_store_parse(buf, out, max, err, sizeof err);
            if (n < 0) {
                ESP_LOGE(TAG, "stored schedule rejected: %s", err);
                n = 0;
            }
        }
        free(buf);
    }
    if (opened) {
        nvs_close(h);
    }
    if (n == 0) {  // one-time migration from the first milestone-4 build, which used LittleFS
        FILE *f = fopen(FS_ROOT "/data/schedule.json", "rb");
        if (f) {
            char *buf = calloc(1, 8193);
            size_t got = buf ? fread(buf, 1, 8192, f) : 0;
            fclose(f);
            char err[48];
            n = got ? sched_store_parse(buf, out, max, err, sizeof err) : 0;
            free(buf);
            if (n > 0 && sched_store_save(out, n)) {
                remove(FS_ROOT "/data/schedule.json");
                ESP_LOGI(TAG, "migrated %d entries from LittleFS", n);
            } else if (n < 0) {
                n = 0;
            }
        }
    }
    ESP_LOGI(TAG, "%d schedule entries", n);
    return n;
}

bool sched_store_save(const sched_entry_t *e, int n)
{
    char *json = sched_store_format(e, n);
    nvs_handle_t h;
    bool ok = json && nvs_open("watch", NVS_READWRITE, &h) == ESP_OK;
    if (ok) {
        ok = nvs_set_blob(h, "schedule", json, strlen(json)) == ESP_OK && nvs_commit(h) == ESP_OK;
        nvs_close(h);
    }
    free(json);
    ESP_LOGI(TAG, "saved %d entries: %s", n, ok ? "ok" : "FAILED");
    return ok;
}
