// Persistent parent settings (NVS namespace "watch").
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char pin[5];            // 4 digits, "" until first setup
    uint8_t volume;         // 0..100
    uint8_t brightness;     // 0..100 (awake)
    uint8_t dim_delay_s;    // seconds without touch before dimming
    uint16_t night_start;   // minutes after midnight, e.g. 20:30 -> 1230
    uint16_t night_end;     // e.g. 07:00 -> 420
} settings_t;

void settings_load(settings_t *s);
bool settings_save(const settings_t *s);
