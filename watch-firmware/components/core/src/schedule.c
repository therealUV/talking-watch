#include "schedule.h"

#include <string.h>
#include <time.h>

#define MIN_S 60

static const sched_entry_t *find_entry(const sched_t *s, uint16_t id)
{
    for (int i = 0; i < s->n_entries; i++) {
        if (s->entries[i].id == id) {
            return &s->entries[i];
        }
    }
    return NULL;
}

// Start of entry `e` on the local date `day_off` days from `now`'s date.
// Returns false if the entry does not run on that weekday.
static bool instance_start(int64_t now, int day_off, const sched_entry_t *e, int64_t *out)
{
    time_t t = (time_t)now;
    struct tm tm;
    localtime_r(&t, &tm);
    // normalise the date at noon so DST jumps (which happen at night) can't shift the day
    tm.tm_mday += day_off;
    tm.tm_hour = 12;
    tm.tm_min = 0;
    tm.tm_sec = 0;
    tm.tm_isdst = -1;
    if (mktime(&tm) == (time_t)-1) {
        return false;
    }
    if (!(e->days & (1u << tm.tm_wday))) {
        return false;
    }
    tm.tm_hour = e->hour;
    tm.tm_min = e->minute;
    tm.tm_sec = 0;
    tm.tm_isdst = -1;  // a time skipped by DST start is normalised forward by mktime
    time_t st = mktime(&tm);
    if (st == (time_t)-1) {
        return false;
    }
    *out = (int64_t)st;
    return true;
}

static bool is_resolved(const sched_t *s, uint16_t id, int64_t start)
{
    for (int i = 0; i < s->res_count; i++) {
        if (s->res_entry[i] == id && s->res_start[i] == start) {
            return true;
        }
    }
    return false;
}

static void mark_resolved(sched_t *s, uint16_t id, int64_t start)
{
    s->res_entry[s->res_head] = id;
    s->res_start[s->res_head] = start;
    s->res_head = (s->res_head + 1) % SCHED_RESOLVED_RING;
    if (s->res_count < SCHED_RESOLVED_RING) {
        s->res_count++;
    }
}

static void emit(sched_t *s, uint16_t id, uint8_t task, int64_t start, int64_t at, sched_outcome_t out)
{
    if (s->cb) {
        sched_event_t ev = {.entry_id = id, .task = task, .scheduled = start, .at = at, .outcome = out};
        s->cb(&ev, s->cb_ctx);
    }
}

static void resolve_active(sched_t *s, int64_t at, sched_outcome_t out)
{
    const sched_entry_t *e = find_entry(s, s->a_entry);
    emit(s, s->a_entry, e ? e->task : 0, s->a_start, at, out);
    mark_resolved(s, s->a_entry, s->a_start);
    s->prev_begin = s->a_begin;
    s->prev_end = at;
    s->active = false;
}

static int backlog_index(const sched_t *s, uint16_t id, int64_t start)
{
    for (int i = 0; i < s->n_backlog; i++) {
        if (s->backlog[i].entry_id == id && s->backlog[i].start == start) {
            return i;
        }
    }
    return -1;
}

static void backlog_remove(sched_t *s, int i)
{
    memmove(&s->backlog[i], &s->backlog[i + 1], sizeof(s->backlog[0]) * (size_t)(s->n_backlog - i - 1));
    s->n_backlog--;
}

// An unfinished instance: keep it for the child to do later, unless it is already too old.
static void to_backlog(sched_t *s, uint16_t id, uint8_t task, int64_t start, int64_t at)
{
    if (at >= start + SCHED_BACKLOG_S) {
        emit(s, id, task, start, at, SCHED_OUT_MISSED);
        mark_resolved(s, id, start);
        return;
    }
    if (s->n_backlog == SCHED_BACKLOG_MAX) {  // full: the oldest one is given up
        sched_backlog_t *o = &s->backlog[0];
        emit(s, o->entry_id, o->task, o->start, at, SCHED_OUT_MISSED);
        mark_resolved(s, o->entry_id, o->start);
        backlog_remove(s, 0);
    }
    s->backlog[s->n_backlog++] = (sched_backlog_t){.entry_id = id, .task = task, .start = start};
}

static void active_to_backlog(sched_t *s, int64_t at)
{
    const sched_entry_t *e = find_entry(s, s->a_entry);
    s->prev_begin = s->a_begin;
    s->prev_end = at;
    s->active = false;
    if (e) {
        to_backlog(s, s->a_entry, e->task, s->a_start, at);
    }
}

// Latest time an instance can still become active. Normally start + expire, but an
// instance that was waiting behind another one gets its full window after that one ends.
static int64_t eligible_until(const sched_t *s, const sched_entry_t *e, int64_t start, int64_t now)
{
    int64_t until = start + (int64_t)e->expire_min * MIN_S;
    int64_t win_begin = start - (int64_t)e->warn_min * MIN_S;
    int64_t bb, be;
    if (s->active) {
        bb = s->a_begin;
        be = now;
    } else {
        bb = s->prev_begin;
        be = s->prev_end;
    }
    if (be > bb && win_begin < be && until > bb) {
        int64_t extended = be + (int64_t)e->expire_min * MIN_S;
        if (extended > until) {
            until = extended;
        }
    }
    return until;
}

void sched_init(sched_t *s, int64_t now, sched_event_cb_t cb, void *ctx)
{
    memset(s, 0, sizeof(*s));
    s->last_tick = now;
    s->cb = cb;
    s->cb_ctx = ctx;
}

void sched_set_entries(sched_t *s, const sched_entry_t *entries, int n)
{
    if (n < 0) {
        n = 0;
    }
    if (n > SCHED_MAX_ENTRIES) {
        n = SCHED_MAX_ENTRIES;
    }
    memcpy(s->entries, entries, sizeof(sched_entry_t) * (size_t)n);
    s->n_entries = n;
    if (s->active) {
        const sched_entry_t *e = find_entry(s, s->a_entry);
        if (!e || !e->enabled) {
            s->active = false;
        }
    }
    for (int i = s->n_backlog - 1; i >= 0; i--) {
        const sched_entry_t *e = find_entry(s, s->backlog[i].entry_id);
        if (!e || !e->enabled) {
            backlog_remove(s, i);
        }
    }
}

static void advance_active(sched_t *s, int64_t now)
{
    const sched_entry_t *e = find_entry(s, s->a_entry);
    if (!e) {
        s->active = false;
        return;
    }
    if (s->a_phase == SCHED_SOON && now >= s->a_start) {
        s->a_phase = SCHED_NOW;
        s->a_now_since = s->a_start > s->a_begin ? s->a_start : s->a_begin;
    }
    if (s->a_phase == SCHED_NOW) {
        int64_t exp = s->a_now_since + (int64_t)e->expire_min * MIN_S;
        if (now >= exp) {
            active_to_backlog(s, exp);
        }
    } else if (s->a_phase == SCHED_DOING) {
        int64_t exp = s->a_doing_since + (int64_t)(e->duration_min + e->expire_min) * MIN_S;
        if (now >= exp) {
            active_to_backlog(s, exp);
        }
    }
}

void sched_tick(sched_t *s, int64_t now)
{
    if (now < s->last_tick) {
        s->last_tick = now;  // clock moved backwards (e.g. first SNTP sync); don't log the gap
    }
    if (s->active) {
        advance_active(s, now);
    }
    for (int i = 0; i < s->n_backlog;) {
        sched_backlog_t b = s->backlog[i];
        if (now >= b.start + SCHED_BACKLOG_S) {
            backlog_remove(s, i);
            emit(s, b.entry_id, b.task, b.start, b.start + SCHED_BACKLOG_S, SCHED_OUT_MISSED);
            mark_resolved(s, b.entry_id, b.start);
        } else {
            i++;
        }
    }

    const sched_entry_t *best = NULL;
    int64_t best_start = 0;
    for (int i = 0; i < s->n_entries; i++) {
        const sched_entry_t *e = &s->entries[i];
        if (!e->enabled) {
            continue;
        }
        for (int off = -1; off <= 1; off++) {
            int64_t start;
            if (!instance_start(now, off, e, &start)) {
                continue;
            }
            if (is_resolved(s, e->id, start) || backlog_index(s, e->id, start) >= 0) {
                continue;
            }
            if (s->active && s->a_entry == e->id && s->a_start == start) {
                continue;
            }
            int64_t until = eligible_until(s, e, start, now);
            if (now >= until) {
                if (until > s->last_tick) {  // expired while we were watching: still doable for a while
                    to_backlog(s, e->id, e->task, start, until);
                }
                continue;
            }
            if (now < start - (int64_t)e->warn_min * MIN_S) {
                continue;
            }
            if (!best || start < best_start || (start == best_start && e->id < best->id)) {
                best = e;
                best_start = start;
            }
        }
    }

    // the next task's time has come and the current one was never started: it makes way
    if (s->active && s->a_phase == SCHED_NOW && best && now >= best_start && best_start > s->a_start) {
        active_to_backlog(s, now);
    }
    if (!s->active && best) {
        s->active = true;
        s->a_entry = best->id;
        s->a_start = best_start;
        s->a_begin = now;
        if (now >= best_start) {
            s->a_phase = SCHED_NOW;
            s->a_now_since = now;
        } else {
            s->a_phase = SCHED_SOON;
        }
    }
    s->last_tick = now;
}

bool sched_start_doing(sched_t *s, int64_t now)
{
    if (!s->active || (s->a_phase != SCHED_NOW && s->a_phase != SCHED_SOON)) {
        return false;
    }
    if (s->a_phase == SCHED_SOON) {  // done early: the child didn't wait for the start time
        s->a_now_since = now;
    }
    s->a_phase = SCHED_DOING;
    s->a_doing_since = now;
    return true;
}

int sched_get_backlog(const sched_t *s, sched_backlog_t *out, int max)
{
    int n = s->n_backlog < max ? s->n_backlog : max;
    memcpy(out, s->backlog, sizeof(out[0]) * (size_t)n);
    return n;
}

bool sched_start_backlog(sched_t *s, int64_t now, uint16_t entry_id, int64_t start)
{
    int i = backlog_index(s, entry_id, start);
    if (i < 0 || (s->active && s->a_phase != SCHED_SOON)) {
        return false;
    }
    backlog_remove(s, i);
    s->active = true;  // a task only announced (SOON) is not resolved: it comes back later
    s->a_entry = entry_id;
    s->a_start = start;
    s->a_begin = now;
    s->a_now_since = now;
    s->a_phase = SCHED_DOING;
    s->a_doing_since = now;
    return true;
}

bool sched_finish(sched_t *s, int64_t now, bool done)
{
    if (!s->active || s->a_phase != SCHED_DOING) {
        return false;
    }
    resolve_active(s, now, done ? SCHED_OUT_DONE : SCHED_OUT_SKIPPED);
    return true;
}

void sched_view(const sched_t *s, int64_t now, sched_view_t *out)
{
    (void)now;
    memset(out, 0, sizeof(*out));
    if (!s->active) {
        out->phase = SCHED_IDLE;
        return;
    }
    const sched_entry_t *e = find_entry(s, s->a_entry);
    if (!e) {
        out->phase = SCHED_IDLE;
        return;
    }
    out->phase = s->a_phase;
    out->entry_id = e->id;
    out->task = e->task;
    out->start = s->a_start;
    switch (s->a_phase) {
    case SCHED_SOON:
        out->phase_begin = s->a_start - (int64_t)e->warn_min * MIN_S;
        out->phase_end = s->a_start;
        break;
    case SCHED_NOW:
        out->phase_begin = s->a_now_since;
        out->phase_end = s->a_now_since + (int64_t)e->expire_min * MIN_S;
        break;
    case SCHED_DOING:
        out->phase_begin = s->a_doing_since;
        out->phase_end = s->a_doing_since + (int64_t)e->duration_min * MIN_S;
        break;
    default:
        break;
    }
}

bool sched_entry_valid(const sched_entry_t *e, int n_tasks)
{
    return e && e->hour < 24 && e->minute < 60 && e->days != 0 && (e->days & ~SCHED_DAYS_ALL) == 0 &&
           e->task < n_tasks && e->warn_min >= 1 && e->warn_min <= 60 && e->duration_min >= 1 &&
           e->duration_min <= 120 && e->expire_min >= 1 && e->expire_min <= 180;
}
