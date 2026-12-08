// Watch behaviour: schedule -> screens, power button -> voice, outcomes -> stickers. Sound only ever follows a button press or tap.
#pragma once
#include <stdbool.h>

#include <stdint.h>

#include "assets_gen.h"
#include "cJSON.h"
#include "schedule.h"
#include "settings.h"

void app_start(settings_t *settings);  // after display + storage + net are up

// for the parent web API (thread-safe)
int app_get_entries(sched_entry_t *out, int max);
bool app_set_entries(const sched_entry_t *e, int n);  // applies + saves
void app_status_json(cJSON *o);
void app_get_settings(settings_t *out);
bool app_set_settings(const settings_t *s);           // applies + saves
void app_preview(const char *task_id, int kind);      // kind 0 = time, 1 = soon, 2 = now
void app_sticker_counts(uint16_t out[STICKER_COUNT]);
