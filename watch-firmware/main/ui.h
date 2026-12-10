// LVGL screens. All functions take the display lock themselves. No text for the child: only digits,
// pictures and the princess. Screens are rebuilt on every show (the previous one is deleted).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "assets_gen.h"

typedef struct {
    void (*on_clock_tap)(void);  // tap on the clock: speak the time
    void (*on_now_tap)(void);    // tap on the NOW screen or the "soon" badge: start the task
    void (*on_done)(void);       // ✓ on the DOING screen
    void (*on_skip)(void);       // ⏭ on the DOING screen
    void (*on_night_toggle)(void);   // 🌙/☀ on the controls screen
    void (*on_volume)(int delta);    // 🔉/🔊 on the controls screen
    void (*on_backlog)(int index);   // tap on an unfinished task on the clock
    void (*on_wake)(void);           // touch while the screen is off (the touch only wakes)
} ui_callbacks_t;

void ui_init(const ui_callbacks_t *cb);
void ui_set_brightness(int percent);
// screen off: backlight 0 and a touch shield that swallows the waking touch
void ui_set_screen_off(bool off);
// ms since the last touch
uint32_t ui_inactive_ms(void);

void ui_show_setup(void);
void ui_show_clock(void);
// unfinished tasks on the clock (up to UI_BACKLOG_MAX icons, oldest first); n = 0 clears
#define UI_BACKLOG_MAX 3
void ui_set_backlog(const char *const *icons, int n);
void ui_set_soon(const char *icon);  // badge next to the princess on the clock; NULL clears
void ui_set_night(bool night);       // dim digits, sleeping princess
void ui_show_now(const char *icon);
void ui_show_doing(const char *icon, int total_s);
void ui_update_doing(int remaining_s);
void ui_show_done(int sticker);      // gift opens, reveals STICKER_NAMES[sticker]
void ui_show_skipped(void);
void ui_show_missed(const char *icon);
// Swipe left on the clock opens the controls screen (sleep toggle, stickers, volume).
void ui_set_sticker_counts(const uint8_t counts[STICKER_COUNT]);  // shown by swiping left on the clock

void ui_update_clock(bool time_valid, int hour24, int minute);
void ui_update_battery(int percent, bool charging);
void ui_set_speaking(bool speaking, float level);
