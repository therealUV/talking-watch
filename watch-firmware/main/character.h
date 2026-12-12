// The figure (princess, or Hero Kid in the boy edition): layered images (body, eyes, mouth, arm, floating extras) with mood animations.
// All calls need the LVGL lock.
#pragma once
#include "lvgl.h"

typedef enum {
    MOOD_IDLE,     // open eyes, blinks, gentle breathing
    MOOD_HAPPY,    // happy eyes, big smile, floating hearts (task done)
    MOOD_EXCITED,  // sparkle eyes, waving, sparkles (task now / soon)
    MOOD_WAVE,     // open eyes, smile, waving (skipped: "bye")
    MOOD_SHRUG,    // open eyes, both hands up (missed)
    MOOD_SLEEPY,   // closed eyes, zzz (night mode)
} mood_t;

lv_obj_t *character_create(lv_obj_t *parent);
void character_set_mood(lv_obj_t *ch, mood_t mood);
// level 0 = closed, 1 = half, 2 = open; -1 = not talking (mouth follows the mood)
void character_set_talk(lv_obj_t *ch, int level);
