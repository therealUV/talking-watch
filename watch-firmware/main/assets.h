// Images rendered by scripts/render_assets.py, loaded on first use from /fs/img/<name>.bin into PSRAM.
#pragma once
#include <stdbool.h>

#include "assets_gen.h"
#include "lvgl.h"

// name like "char/body" or "icon/toothbrush". Returns NULL if the file is missing. Call with the LVGL lock held.
const lv_image_dsc_t *asset_get(const char *name);
// Placement offset inside its canvas (character parts share one canvas). false if unknown.
bool asset_pos(const char *name, int *x, int *y);
// lv_image showing the asset at its canvas offset inside parent. Hidden placeholder if missing.
lv_obj_t *asset_image(lv_obj_t *parent, const char *name);
