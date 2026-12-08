// Task history for the parent page: ring of the last EVLOG_MAX outcomes, persisted in NVS
// (survives restarts and filesystem reflashes).
#pragma once
#include <stdint.h>

#define EVLOG_MAX 200
#define EVLOG_NO_STICKER 255

typedef struct {
    int64_t scheduled;  // instance start (epoch)
    int64_t at;         // when it happened (epoch)
    uint8_t task;       // taskdb index
    uint8_t outcome;    // sched_outcome_t
    uint8_t sticker;    // STICKER_NAMES index or EVLOG_NO_STICKER
} evlog_t;

void evlog_load(void);
void evlog_add(const evlog_t *e);
// Copies up to max entries, newest first. Thread-safe.
int evlog_get(evlog_t *out, int max);
