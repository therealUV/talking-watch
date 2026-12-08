#include "eventlog.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

// packed on-flash record: 4 + 4 + 1 + 1 + 1 + 1 = 12 bytes (epoch seconds fit 32 bits until 2106 unsigned)
typedef struct __attribute__((packed)) {
    uint32_t scheduled, at;
    uint8_t task, outcome, sticker, pad;
} rec_t;

typedef struct __attribute__((packed)) {
    uint16_t head, count;
    rec_t r[EVLOG_MAX];
} ring_t;

static ring_t *s_ring;
static SemaphoreHandle_t s_mtx;

void evlog_load(void)
{
    s_mtx = xSemaphoreCreateMutex();
    s_ring = heap_caps_calloc(1, sizeof *s_ring, MALLOC_CAP_SPIRAM);
    nvs_handle_t h;
    size_t len = sizeof *s_ring;
    if (nvs_open("watch", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "evlog", s_ring, &len) != ESP_OK || len != sizeof *s_ring || s_ring->head >= EVLOG_MAX ||
            s_ring->count > EVLOG_MAX) {
            memset(s_ring, 0, sizeof *s_ring);
        }
        nvs_close(h);
    }
    ESP_LOGI("evlog", "%d history entries", s_ring->count);
}

void evlog_add(const evlog_t *e)
{
    if (!s_ring) {
        return;
    }
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_ring->r[s_ring->head] = (rec_t){(uint32_t)e->scheduled, (uint32_t)e->at, e->task, e->outcome, e->sticker, 0};
    s_ring->head = (s_ring->head + 1) % EVLOG_MAX;
    if (s_ring->count < EVLOG_MAX) {
        s_ring->count++;
    }
    nvs_handle_t h;
    if (nvs_open("watch", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "evlog", s_ring, sizeof *s_ring);
        nvs_commit(h);
        nvs_close(h);
    }
    xSemaphoreGive(s_mtx);
}

int evlog_get(evlog_t *out, int max)
{
    if (!s_ring) {
        return 0;
    }
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    int n = s_ring->count < max ? s_ring->count : max;
    for (int i = 0; i < n; i++) {
        const rec_t *r = &s_ring->r[(s_ring->head - 1 - i + 2 * EVLOG_MAX) % EVLOG_MAX];
        out[i] = (evlog_t){r->scheduled, r->at, r->task, r->outcome, r->sticker};
    }
    xSemaphoreGive(s_mtx);
    return n;
}
