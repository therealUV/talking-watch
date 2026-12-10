// Task schedule + per-instance state machine. Pure C, no ESP-IDF dependencies.
//
// Times are Unix epoch seconds. Local wall-clock conversion uses localtime_r/mktime,
// so the caller must have set TZ (Israel: "IST-2IDT,M3.4.4/26,M10.5.0") and called tzset().
//
// Instance lifecycle (one scheduled occurrence of an entry on one date):
//   IDLE -> SOON (start - warn) -> NOW (start) -> DOING (child taps icon) -> DONE / SKIPPED
//   SOON --(child taps the badge: doing it early)--> DOING
//   NOW --(expire_min with no reaction, or the next task's start time)--> BACKLOG
//   DOING --(duration_min + expire_min with no button press)--> BACKLOG
//   BACKLOG --(child taps it on the clock)--> DOING
//   BACKLOG --(SCHED_BACKLOG_S after the scheduled start)--> MISSED
// Only one instance is active at a time. A task in DOING is never interrupted: a task whose
// start arrives meanwhile waits and gets its full expire window once DOING ends. A task in
// NOW that nobody started yet makes way for the next one and moves to the backlog.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCHED_MAX_ENTRIES   32
#define SCHED_RESOLVED_RING 64
#define SCHED_BACKLOG_MAX   3           // unfinished tasks shown on the clock
#define SCHED_BACKLOG_S     (90 * 60)   // ... until this long after their start, then MISSED

#define SCHED_DAY_SUN (1u << 0)
#define SCHED_DAY_MON (1u << 1)
#define SCHED_DAY_TUE (1u << 2)
#define SCHED_DAY_WED (1u << 3)
#define SCHED_DAY_THU (1u << 4)
#define SCHED_DAY_FRI (1u << 5)
#define SCHED_DAY_SAT (1u << 6)
#define SCHED_DAYS_ALL     0x7Fu
#define SCHED_DAYS_SUN_THU 0x1Fu
#define SCHED_DAYS_FRI_SAT 0x60u

typedef enum { SCHED_IDLE = 0, SCHED_SOON, SCHED_NOW, SCHED_DOING } sched_phase_t;
typedef enum { SCHED_OUT_DONE = 0, SCHED_OUT_SKIPPED, SCHED_OUT_MISSED } sched_outcome_t;

typedef struct {
    uint16_t id;           // stable, unique per entry (assigned by the web page)
    uint8_t task;          // index into tasks.json
    uint8_t hour, minute;  // local wall-clock, 24h
    uint8_t days;          // SCHED_DAY_* bits (bit0 = Sunday, matches tm_wday)
    uint8_t warn_min;      // SOON window length (default 10)
    uint8_t duration_min;  // DOING ring length (default 3)
    uint8_t expire_min;    // NOW window length (default 30)
    bool enabled;
} sched_entry_t;

typedef struct {
    uint16_t entry_id;
    uint8_t task;
    int64_t scheduled;  // instance start (epoch)
    int64_t at;         // when the outcome happened (epoch)
    sched_outcome_t outcome;
} sched_event_t;

typedef struct {
    uint16_t entry_id;
    uint8_t task;
    int64_t start;  // scheduled instance start
} sched_backlog_t;

typedef void (*sched_event_cb_t)(const sched_event_t *ev, void *ctx);

typedef struct {
    sched_phase_t phase;
    uint16_t entry_id;
    uint8_t task;
    int64_t start;        // scheduled instance start
    int64_t phase_begin;  // for ring progress: SOON = start-warn, NOW = active since, DOING = tap time
    int64_t phase_end;    // SOON = start, NOW = expiry, DOING = tap + duration
} sched_view_t;

typedef struct {
    sched_entry_t entries[SCHED_MAX_ENTRIES];
    int n_entries;

    // active instance
    bool active;
    uint16_t a_entry;
    int64_t a_start;
    sched_phase_t a_phase;
    int64_t a_begin;        // when it became the active instance
    int64_t a_now_since;   // when it entered NOW
    int64_t a_doing_since;  // when it entered DOING

    // previous active period (for waiting overlaps)
    int64_t prev_begin, prev_end;

    // recently resolved instances (entry id + start), to never fire twice
    uint16_t res_entry[SCHED_RESOLVED_RING];
    int64_t res_start[SCHED_RESOLVED_RING];
    int res_head, res_count;

    // unfinished instances the child can still do (oldest first)
    sched_backlog_t backlog[SCHED_BACKLOG_MAX];
    int n_backlog;

    int64_t last_tick;
    sched_event_cb_t cb;
    void *cb_ctx;
} sched_t;

void sched_init(sched_t *s, int64_t now, sched_event_cb_t cb, void *ctx);

// Replace all entries (e.g. after the parent saves the schedule). Keeps resolved history.
// If the active instance's entry was removed or disabled, it is dropped silently.
void sched_set_entries(sched_t *s, const sched_entry_t *entries, int n);

// Advance to `now`. Call every second or so (and right after waking). Emits MISSED events.
void sched_tick(sched_t *s, int64_t now);

// Child tapped the big task icon in NOW, or the "soon" badge (doing it early).
// Returns true if it moved to DOING.
bool sched_start_doing(sched_t *s, int64_t now);

// Child pressed done (true) or skip (false) in DOING. Returns true if accepted.
bool sched_finish(sched_t *s, int64_t now, bool done);

// Unfinished instances, oldest first. Returns the count.
int sched_get_backlog(const sched_t *s, sched_backlog_t *out, int max);

// Child tapped an unfinished task on the clock: it goes straight to DOING.
// Refused while another task is in NOW or DOING. Returns true if accepted.
bool sched_start_backlog(sched_t *s, int64_t now, uint16_t entry_id, int64_t start);

// Current state for the UI.
void sched_view(const sched_t *s, int64_t now, sched_view_t *out);

// Range checks for one entry loaded from JSON (overlap warnings live in the web page).
bool sched_entry_valid(const sched_entry_t *e, int n_tasks);

#ifdef __cplusplus
}
#endif
