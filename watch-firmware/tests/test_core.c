// Host unit tests for the pure core modules. Build + run: make -C tests
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "clip_name.h"
#include "schedule.h"
#include "sticker_pick.h"

static int g_fail, g_pass;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) {                                                       \
            g_pass++;                                                     \
        } else {                                                          \
            g_fail++;                                                     \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)

// local wall-clock -> epoch (TZ is Israel)
static int64_t L(int y, int mo, int d, int h, int mi)
{
    struct tm tm = {.tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_isdst = -1};
    return (int64_t)mktime(&tm);
}

#define MAX_EV 64
static sched_event_t g_ev[MAX_EV];
static int g_nev;
static void on_event(const sched_event_t *ev, void *ctx)
{
    (void)ctx;
    if (g_nev < MAX_EV) {
        g_ev[g_nev] = *ev;
    }
    g_nev++;
}

static sched_entry_t E(uint16_t id, int h, int m, uint8_t days)
{
    sched_entry_t e = {.id = id, .task = 0, .hour = (uint8_t)h, .minute = (uint8_t)m, .days = days,
                       .warn_min = 10, .duration_min = 3, .expire_min = 30, .enabled = true};
    return e;
}

static void run(sched_t *s, int64_t from, int64_t to, int step)
{
    for (int64_t t = from; t <= to; t += step) {
        sched_tick(s, t);
    }
}

static sched_phase_t phase_at(sched_t *s, int64_t t)
{
    sched_tick(s, t);
    sched_view_t v;
    sched_view(s, t, &v);
    return v.phase;
}

static void test_clip_names(void)
{
    char b[40];
    CHECK(clip_time_path(0, 5, b, sizeof b) == 0 && strcmp(b, "time/h12_m05.mp3") == 0);
    CHECK(clip_time_path(12, 0, b, sizeof b) == 0 && strcmp(b, "time/h12_m00.mp3") == 0);
    CHECK(clip_time_path(12, 1, b, sizeof b) == 0 && strcmp(b, "time/h12_m01.mp3") == 0);
    CHECK(clip_time_path(13, 1, b, sizeof b) == 0 && strcmp(b, "time/h01_m01.mp3") == 0);
    CHECK(clip_time_path(1, 11, b, sizeof b) == 0 && strcmp(b, "time/h01_m11.mp3") == 0);
    CHECK(clip_time_path(23, 59, b, sizeof b) == 0 && strcmp(b, "time/h11_m59.mp3") == 0);
    CHECK(clip_time_path(7, 42, b, sizeof b) == 0 && strcmp(b, "time/h07_m42.mp3") == 0);
    CHECK(clip_time_path(24, 0, b, sizeof b) == -1);
    CHECK(clip_time_path(5, 60, b, sizeof b) == -1);
    CHECK(clip_time_path(5, 5, b, 10) == -1);  // buffer too small
    CHECK(clip_task_path("brush_teeth", false, b, sizeof b) == 0 && strcmp(b, "task/brush_teeth_soon.mp3") == 0);
    CHECK(clip_task_path("sleep", true, b, sizeof b) == 0 && strcmp(b, "task/sleep_now.mp3") == 0);
    CHECK(clip_task_path("../x", true, b, sizeof b) == -1);
    CHECK(clip_hour12(0) == 12 && clip_hour12(12) == 12 && clip_hour12(15) == 3);
}

static void test_basic_done(void)
{
    sched_t s;
    g_nev = 0;
    int64_t t0 = L(2026, 12, 7, 7, 0);  // Monday
    sched_init(&s, t0, on_event, NULL);
    sched_entry_t e = E(1, 7, 30, SCHED_DAYS_ALL);
    sched_set_entries(&s, &e, 1);
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 19)) == SCHED_IDLE);
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 20)) == SCHED_SOON);
    sched_view_t v;
    sched_view(&s, L(2026, 12, 7, 7, 20), &v);
    CHECK(v.phase_begin == L(2026, 12, 7, 7, 20) && v.phase_end == L(2026, 12, 7, 7, 30));
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 30)) == SCHED_NOW);
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 7, 31)));
    sched_view(&s, L(2026, 12, 7, 7, 31), &v);
    CHECK(v.phase == SCHED_DOING && v.phase_end - v.phase_begin == 3 * 60);
    CHECK(sched_finish(&s, L(2026, 12, 7, 7, 32), true));
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_DONE && g_ev[0].scheduled == L(2026, 12, 7, 7, 30));
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 35)) == SCHED_IDLE);
    run(&s, L(2026, 12, 7, 7, 35), L(2026, 12, 7, 9, 0), 30);
    CHECK(g_nev == 1);  // never fires twice
    // next day fires again
    run(&s, L(2026, 12, 7, 9, 0), L(2026, 12, 8, 7, 21), 60);
    CHECK(phase_at(&s, L(2026, 12, 8, 7, 21)) == SCHED_SOON);

    // done early: the badge is tapped during SOON; the instance never comes back
    g_nev = 0;
    CHECK(sched_start_doing(&s, L(2026, 12, 8, 7, 22)));
    CHECK(phase_at(&s, L(2026, 12, 8, 7, 24)) == SCHED_DOING);
    CHECK(phase_at(&s, L(2026, 12, 8, 7, 30)) == SCHED_DOING);  // the start time doesn't reset it
    CHECK(sched_finish(&s, L(2026, 12, 8, 7, 31), true));
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_DONE && g_ev[0].scheduled == L(2026, 12, 8, 7, 30));
    run(&s, L(2026, 12, 8, 7, 31), L(2026, 12, 8, 10, 0), 60);
    CHECK(g_nev == 1 && s.n_backlog == 0);
    // nothing to start while idle
    CHECK(!sched_start_doing(&s, L(2026, 12, 8, 10, 0)));
}

static void test_skip_and_missed(void)
{
    sched_t s;
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 7, 0), on_event, NULL);
    sched_entry_t e = E(1, 7, 30, SCHED_DAYS_ALL);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 7, 7, 0), L(2026, 12, 7, 7, 30), 60);
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 7, 30)));
    CHECK(sched_finish(&s, L(2026, 12, 7, 7, 31), false));
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_SKIPPED);

    // missed: no reaction for expire_min after start
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 7, 0), on_event, NULL);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 7, 7, 0), L(2026, 12, 7, 7, 59), 60);
    CHECK(g_nev == 0);
    CHECK(phase_at(&s, L(2026, 12, 7, 8, 0)) == SCHED_IDLE);
    CHECK(g_nev == 0 && s.n_backlog == 1);  // unfinished, not missed yet
    run(&s, L(2026, 12, 7, 8, 0), L(2026, 12, 7, 8, 59), 60);
    CHECK(g_nev == 0);
    CHECK(phase_at(&s, L(2026, 12, 7, 9, 0)) == SCHED_IDLE);  // 90 min after the start
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_MISSED && g_ev[0].at == L(2026, 12, 7, 9, 0) && s.n_backlog == 0);

    // DOING with no button press auto-closes after duration + expire
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 7, 0), on_event, NULL);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 7, 7, 0), L(2026, 12, 7, 7, 30), 60);
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 7, 30)));
    CHECK(phase_at(&s, L(2026, 12, 7, 8, 2)) == SCHED_DOING);
    CHECK(phase_at(&s, L(2026, 12, 7, 8, 3)) == SCHED_IDLE);
    CHECK(g_nev == 0 && s.n_backlog == 1);
    run(&s, L(2026, 12, 7, 8, 3), L(2026, 12, 7, 9, 0), 60);
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_MISSED);
}

static void test_days_of_week(void)
{
    sched_t s;
    g_nev = 0;
    sched_init(&s, L(2026, 12, 11, 7, 0), on_event, NULL);  // Friday
    sched_entry_t e = E(1, 7, 30, SCHED_DAYS_SUN_THU);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 11, 7, 0), L(2026, 12, 12, 23, 0), 60);  // Fri + Sat
    CHECK(g_nev == 0);
    CHECK(phase_at(&s, L(2026, 12, 13, 7, 25)) == SCHED_SOON);  // Sunday

    sched_entry_t w = E(2, 9, 0, SCHED_DAYS_FRI_SAT);
    g_nev = 0;
    sched_init(&s, L(2026, 12, 10, 8, 0), on_event, NULL);  // Thursday
    sched_set_entries(&s, &w, 1);
    CHECK(phase_at(&s, L(2026, 12, 10, 9, 0)) == SCHED_IDLE);
    CHECK(phase_at(&s, L(2026, 12, 11, 9, 0)) == SCHED_NOW);  // Friday
}

static void test_midnight(void)
{
    sched_t s;
    g_nev = 0;
    // 00:05 on Monday only; SOON window starts Sunday 23:55
    sched_init(&s, L(2026, 12, 6, 23, 50), on_event, NULL);  // Sunday
    sched_entry_t e = E(1, 0, 5, SCHED_DAY_MON);
    sched_set_entries(&s, &e, 1);
    CHECK(phase_at(&s, L(2026, 12, 6, 23, 54)) == SCHED_IDLE);
    CHECK(phase_at(&s, L(2026, 12, 6, 23, 56)) == SCHED_SOON);
    sched_view_t v;
    sched_view(&s, L(2026, 12, 6, 23, 56), &v);
    CHECK(v.start == L(2026, 12, 7, 0, 5));
    CHECK(phase_at(&s, L(2026, 12, 7, 0, 5)) == SCHED_NOW);

    // 23:50 task whose NOW window runs past midnight
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 23, 0), on_event, NULL);
    sched_entry_t f = E(2, 23, 50, SCHED_DAY_MON);
    sched_set_entries(&s, &f, 1);
    CHECK(phase_at(&s, L(2026, 12, 7, 23, 50)) == SCHED_NOW);
    CHECK(phase_at(&s, L(2026, 12, 8, 0, 10)) == SCHED_NOW);  // Tuesday, still yesterday's instance
    CHECK(phase_at(&s, L(2026, 12, 8, 0, 20)) == SCHED_IDLE);
    run(&s, L(2026, 12, 8, 0, 20), L(2026, 12, 8, 1, 20), 60);
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_MISSED);
}

static void test_overlap(void)
{
    sched_t s;
    sched_view_t v;
    sched_entry_t es[2] = {E(1, 19, 0, SCHED_DAYS_ALL), E(2, 19, 10, SCHED_DAYS_ALL)};

    // A done late; B waited and gets its full 30 minutes after A ends
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 18, 40), on_event, NULL);
    sched_set_entries(&s, es, 2);
    CHECK(phase_at(&s, L(2026, 12, 7, 18, 55)) == SCHED_SOON);
    sched_view(&s, 0, &v);
    CHECK(v.entry_id == 1);
    run(&s, L(2026, 12, 7, 18, 55), L(2026, 12, 7, 19, 5), 60);
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 19, 5)));
    run(&s, L(2026, 12, 7, 19, 5), L(2026, 12, 7, 19, 20), 60);
    CHECK(sched_finish(&s, L(2026, 12, 7, 19, 20), true));
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 20)) == SCHED_NOW);
    sched_view(&s, 0, &v);
    CHECK(v.entry_id == 2 && v.phase_end == L(2026, 12, 7, 19, 50));
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 45)) == SCHED_NOW);
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 50)) == SCHED_IDLE);
    CHECK(g_nev == 1 && g_ev[0].entry_id == 1 && s.n_backlog == 1 && s.backlog[0].entry_id == 2);

    // nobody reacts: B's start pushes A (never started) to the backlog
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 18, 40), on_event, NULL);
    sched_set_entries(&s, es, 2);
    run(&s, L(2026, 12, 7, 18, 40), L(2026, 12, 7, 19, 9), 60);
    sched_view(&s, 0, &v);
    CHECK(v.phase == SCHED_NOW && v.entry_id == 1);
    run(&s, L(2026, 12, 7, 19, 9), L(2026, 12, 7, 19, 10), 60);
    sched_view(&s, 0, &v);
    CHECK(v.phase == SCHED_NOW && v.entry_id == 2 && v.phase_end == L(2026, 12, 7, 19, 40));
    CHECK(g_nev == 0 && s.n_backlog == 1 && s.backlog[0].entry_id == 1);
    run(&s, L(2026, 12, 7, 19, 10), L(2026, 12, 7, 20, 45), 60);
    CHECK(g_nev == 2 && g_ev[0].entry_id == 1 && g_ev[0].at == L(2026, 12, 7, 20, 30));
    CHECK(g_ev[1].entry_id == 2 && g_ev[1].at == L(2026, 12, 7, 20, 40) && g_ev[1].outcome == SCHED_OUT_MISSED);
}

static void test_backlog(void)
{
    sched_t s;
    sched_view_t v;
    sched_backlog_t b[SCHED_BACKLOG_MAX];
    sched_entry_t es[2] = {E(1, 19, 0, SCHED_DAYS_ALL), E(2, 19, 10, SCHED_DAYS_ALL)};
    es[1].task = 5;

    // A is being done when B's time comes: A is not interrupted, B waits
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 18, 40), on_event, NULL);
    sched_set_entries(&s, es, 2);
    run(&s, L(2026, 12, 7, 18, 40), L(2026, 12, 7, 19, 8), 60);
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 19, 8)));
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 12)) == SCHED_DOING);
    sched_view(&s, 0, &v);
    CHECK(v.entry_id == 1 && s.n_backlog == 0);

    // A skipped by B, then done from the backlog after B
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 18, 40), on_event, NULL);
    sched_set_entries(&s, es, 2);
    run(&s, L(2026, 12, 7, 18, 40), L(2026, 12, 7, 19, 10), 60);
    CHECK(sched_get_backlog(&s, b, SCHED_BACKLOG_MAX) == 1 && b[0].entry_id == 1);
    CHECK(!sched_start_backlog(&s, L(2026, 12, 7, 19, 11), 1, b[0].start));  // B is on screen
    CHECK(sched_start_doing(&s, L(2026, 12, 7, 19, 11)));
    CHECK(sched_finish(&s, L(2026, 12, 7, 19, 12), true));
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 13)) == SCHED_IDLE);
    CHECK(!sched_start_backlog(&s, L(2026, 12, 7, 19, 13), 1, b[0].start + 60));  // wrong instance
    CHECK(sched_start_backlog(&s, L(2026, 12, 7, 19, 13), 1, b[0].start));
    sched_view(&s, 0, &v);
    CHECK(v.phase == SCHED_DOING && v.entry_id == 1 && s.n_backlog == 0);
    CHECK(sched_finish(&s, L(2026, 12, 7, 19, 14), true));
    CHECK(g_nev == 2 && g_ev[1].entry_id == 1 && g_ev[1].outcome == SCHED_OUT_DONE &&
          g_ev[1].scheduled == L(2026, 12, 7, 19, 0));
    run(&s, L(2026, 12, 7, 19, 14), L(2026, 12, 7, 23, 0), 60);
    CHECK(g_nev == 2);  // never comes back

    // backlog item started while the next task is only announced (SOON): that one still comes
    es[1].hour = 20;
    es[1].minute = 0;
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 18, 40), on_event, NULL);
    sched_set_entries(&s, es, 2);
    run(&s, L(2026, 12, 7, 18, 40), L(2026, 12, 7, 19, 55), 60);
    CHECK(s.n_backlog == 1);
    sched_view(&s, 0, &v);
    CHECK(v.phase == SCHED_SOON && v.entry_id == 2);
    CHECK(sched_start_backlog(&s, L(2026, 12, 7, 19, 55), 1, L(2026, 12, 7, 19, 0)));
    CHECK(sched_finish(&s, L(2026, 12, 7, 19, 57), false));
    CHECK(phase_at(&s, L(2026, 12, 7, 19, 58)) == SCHED_SOON);
    CHECK(phase_at(&s, L(2026, 12, 7, 20, 0)) == SCHED_NOW);
    CHECK(g_nev == 1 && g_ev[0].outcome == SCHED_OUT_SKIPPED);

    // full backlog: the oldest is given up; deleting an entry drops its backlog item
    sched_entry_t many[5];
    for (int i = 0; i < 5; i++) {
        many[i] = E((uint16_t)(10 + i), 9, (uint8_t)(i * 5), SCHED_DAYS_ALL);
    }
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 8, 0), on_event, NULL);
    sched_set_entries(&s, many, 5);
    run(&s, L(2026, 12, 7, 8, 0), L(2026, 12, 7, 9, 21), 60);
    CHECK(s.n_backlog == 3 && g_nev == 1 && g_ev[0].entry_id == 10);
    CHECK(s.backlog[0].entry_id == 11 && s.backlog[2].entry_id == 13);
    sched_set_entries(&s, many + 2, 3);  // 10 and 11 removed
    CHECK(s.n_backlog == 2 && s.backlog[0].entry_id == 12);
}

static int count_run(sched_entry_t e, int64_t from, int64_t to)
{
    sched_t s;
    g_nev = 0;
    sched_init(&s, from, on_event, NULL);
    sched_set_entries(&s, &e, 1);
    int activations = 0;
    sched_phase_t prev = SCHED_IDLE;
    for (int64_t t = from; t <= to; t += 30) {
        sched_tick(&s, t);
        sched_view_t v;
        sched_view(&s, t, &v);
        if (prev == SCHED_IDLE && v.phase != SCHED_IDLE) {
            activations++;
        }
        prev = v.phase;
    }
    return activations;
}

static void test_dst(void)
{
    // Israel DST 2026 starts Fri 27 Mar 02:00 -> 03:00; 02:30 does not exist that night
    int64_t a = L(2026, 3, 27, 0, 0), b = L(2026, 3, 27, 6, 0);
    CHECK(b - a == 5 * 3600);  // sanity: TZ rules applied
    CHECK(count_run(E(1, 2, 30, SCHED_DAYS_ALL), a, b) == 1);
    CHECK(g_nev == 1);
    CHECK(count_run(E(2, 7, 0, SCHED_DAYS_ALL), a, b + 3 * 3600) == 1);

    // DST ends Sun 25 Oct 02:00 -> 01:00; 01:30 happens twice but must fire once
    a = L(2026, 10, 25, 0, 0);
    b = a + 6 * 3600;
    CHECK(count_run(E(3, 1, 30, SCHED_DAYS_ALL), a, b) == 1);
    CHECK(g_nev == 1);

    // the clock clip for a local time across the change: 03:00 IDT on DST start day
    time_t t = (time_t)L(2026, 3, 27, 3, 0);
    struct tm tm;
    localtime_r(&t, &tm);
    char p[40];
    clip_time_path(tm.tm_hour, tm.tm_min, p, sizeof p);
    CHECK(strcmp(p, "time/h03_m00.mp3") == 0);
}

static void test_boot_and_edits(void)
{
    sched_t s;
    sched_entry_t e = E(1, 7, 30, SCHED_DAYS_ALL);
    // boot after the window: no retro-active "missed"
    g_nev = 0;
    sched_init(&s, L(2026, 12, 7, 9, 0), on_event, NULL);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 7, 9, 0), L(2026, 12, 7, 10, 0), 60);
    CHECK(g_nev == 0);
    // boot inside NOW window: goes straight to NOW
    sched_init(&s, L(2026, 12, 7, 7, 40), on_event, NULL);
    sched_set_entries(&s, &e, 1);
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 40)) == SCHED_NOW);
    // parent deletes the active entry: back to idle without an event
    g_nev = 0;
    sched_set_entries(&s, NULL, 0);
    CHECK(phase_at(&s, L(2026, 12, 7, 7, 41)) == SCHED_IDLE && g_nev == 0);
    // disabled entries never fire
    e.enabled = false;
    sched_init(&s, L(2026, 12, 7, 7, 0), on_event, NULL);
    sched_set_entries(&s, &e, 1);
    run(&s, L(2026, 12, 7, 7, 0), L(2026, 12, 7, 9, 0), 60);
    CHECK(g_nev == 0);
    // validation
    sched_entry_t ok = E(1, 7, 30, SCHED_DAYS_ALL), bad = ok;
    CHECK(sched_entry_valid(&ok, 11));
    bad.hour = 24;
    CHECK(!sched_entry_valid(&bad, 11));
    bad = ok;
    bad.days = 0;
    CHECK(!sched_entry_valid(&bad, 11));
    bad = ok;
    bad.task = 11;
    CHECK(!sched_entry_valid(&bad, 11));
}

static void test_stickers(void)
{
    uint16_t c[3] = {0, 5, 0};
    int hits[3] = {0};
    for (uint32_t r = 0; r < 9000; r++) {
        int i = sticker_pick(c, 3, r);
        CHECK(i >= 0 && i < 3);
        hits[i]++;
    }
    CHECK(hits[0] == 4000 && hits[1] == 1000 && hits[2] == 4000);  // 4:1:4
    CHECK(sticker_pick(c, 0, 1) == -1);
}

int main(void)
{
    setenv("TZ", "IST-2IDT,M3.4.4/26,M10.5.0", 1);
    tzset();
    test_clip_names();
    test_basic_done();
    test_skip_and_missed();
    test_days_of_week();
    test_midnight();
    test_overlap();
    test_backlog();
    test_dst();
    test_boot_and_edits();
    test_stickers();
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
