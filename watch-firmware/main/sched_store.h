// Schedule persistence: NVS key "schedule" (JSON text, survives filesystem reflashes)
//   {"version":1,"entries":[{"id":1,"task":"brush_teeth","time":"07:30","days":31,
//                            "warn":10,"duration":3,"expire":30,"enabled":true}, ...]}
// days: bit0 = Sunday ... bit6 = Saturday. Tasks are referenced by id so reordering tasks.json is safe.
#pragma once
#include <stdbool.h>

#include "schedule.h"

#define SCHED_STORE_VERSION 1

// Parse JSON text into entries. Returns count, or -1 with a short reason in err (Hebrew-free, for logs/UI).
int sched_store_parse(const char *json, sched_entry_t *out, int max, char *err, int err_len);
// Serialize entries to a newly malloc'd JSON string (caller frees).
char *sched_store_format(const sched_entry_t *e, int n);
int sched_store_load(sched_entry_t *out, int max);  // 0 entries if missing
bool sched_store_save(const sched_entry_t *e, int n);
