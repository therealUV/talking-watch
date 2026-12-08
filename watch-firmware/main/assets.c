#include "assets.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "storage.h"

static const char *TAG = "assets";
static lv_image_dsc_t *s_cache[ASSET_COUNT];
static bool s_failed[ASSET_COUNT];

static int find(const char *name)
{
    for (int i = 0; i < ASSET_COUNT; i++) {
        if (strcmp(ASSET_POS[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

bool asset_pos(const char *name, int *x, int *y)
{
    int i = find(name);
    if (i < 0) {
        return false;
    }
    *x = ASSET_POS[i].x;
    *y = ASSET_POS[i].y;
    return true;
}

const lv_image_dsc_t *asset_get(const char *name)
{
    int i = find(name);
    if (i < 0) {
        ESP_LOGW(TAG, "unknown asset %s", name);
        return NULL;
    }
    if (s_cache[i] || s_failed[i]) {
        return s_cache[i];
    }
    char path[96];
    snprintf(path, sizeof path, FS_ROOT "/img/%s.bin", name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        ESP_LOGW(TAG, "missing %s", path);
        s_failed[i] = true;
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    lv_image_dsc_t *d = heap_caps_calloc(1, sizeof *d, MALLOC_CAP_SPIRAM);
    uint8_t *data = size > 12 ? heap_caps_malloc(size - 12, MALLOC_CAP_SPIRAM) : NULL;
    if (!d || !data || fread(&d->header, 1, 12, f) != 12 || fread(data, 1, size - 12, f) != (size_t)(size - 12) ||
        d->header.magic != LV_IMAGE_HEADER_MAGIC) {
        ESP_LOGE(TAG, "bad image %s", path);
        fclose(f);
        heap_caps_free(d);
        heap_caps_free(data);
        s_failed[i] = true;
        return NULL;
    }
    fclose(f);
    d->data = data;
    d->data_size = size - 12;
    s_cache[i] = d;
    return d;
}

lv_obj_t *asset_image(lv_obj_t *parent, const char *name)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    const lv_image_dsc_t *d = asset_get(name);
    if (d) {
        lv_image_set_src(img, d);
    } else {
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
    }
    int x, y;
    if (asset_pos(name, &x, &y)) {
        lv_obj_set_pos(img, x, y);
    }
    return img;
}
