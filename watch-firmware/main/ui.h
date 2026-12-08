// LVGL screens. All functions take the display lock themselves.
#pragma once
#include <stdbool.h>

typedef void (*ui_tap_cb_t)(void);

void ui_init(ui_tap_cb_t on_clock_tap);
void ui_set_brightness(int percent);
void ui_show_setup(void);
void ui_show_clock(void);

// Called ~4x per second by the app task.
void ui_update_clock(bool time_valid, int hour24, int minute);
void ui_update_battery(int percent, bool charging);
void ui_set_speaking(bool speaking, float level);
