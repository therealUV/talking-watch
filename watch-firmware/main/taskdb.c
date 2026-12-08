#include "taskdb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "storage.h"

static const char *TAG = "taskdb";
static task_info_t s_tasks[TASKDB_MAX];
static int s_n;

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(n + 1);
    if (buf && fread(buf, 1, n, f) == (size_t)n) {
        buf[n] = 0;
    } else {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}

bool taskdb_load(void)
{
    char *text = read_file(FS_ROOT "/data/tasks.json");
    cJSON *root = text ? cJSON_Parse(text) : NULL;
    free(text);
    cJSON *arr = cJSON_GetObjectItem(root, "tasks");
    s_n = 0;
    cJSON *t;
    cJSON_ArrayForEach(t, arr)
    {
        if (s_n >= TASKDB_MAX) {
            break;
        }
        const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(t, "id"));
        const char *icon = cJSON_GetStringValue(cJSON_GetObjectItem(t, "icon"));
        const char *he = cJSON_GetStringValue(cJSON_GetObjectItem(t, "he"));
        cJSON *dur = cJSON_GetObjectItem(t, "default_duration_minutes");
        if (!id || !icon) {
            continue;
        }
        task_info_t *d = &s_tasks[s_n++];
        snprintf(d->id, sizeof d->id, "%s", id);
        snprintf(d->icon, sizeof d->icon, "%s", icon);
        snprintf(d->he, sizeof d->he, "%s", he ? he : id);
        d->default_duration_min = cJSON_IsNumber(dur) ? dur->valueint : 5;
    }
    cJSON_Delete(root);
    ESP_LOGI(TAG, "%d tasks", s_n);
    return s_n > 0;
}

int taskdb_count(void) { return s_n; }

const task_info_t *taskdb_get(int i) { return i >= 0 && i < s_n ? &s_tasks[i] : NULL; }

int taskdb_find(const char *id)
{
    for (int i = 0; id && i < s_n; i++) {
        if (strcmp(s_tasks[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}
