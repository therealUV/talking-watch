#include "character.h"

#include <stdlib.h>

#include "assets.h"
#include "sdkconfig.h"

// Edition differences (boy = Hero Kid): cape flutter, fist-up Happy, star/bolt extras floating in front,
// "oh" mouth when missed, a bigger hover when Excited. The girl edition is unchanged.
#if CONFIG_WATCH_EDITION_BOY
#define HERO 1
#define EXTRA_HAPPY "char/star"
#define EXTRA_EXCITED "char/bolt"
#else
#define HERO 0
#define EXTRA_HAPPY "char/heart"
#define EXTRA_EXCITED "char/sparkle"
#endif

typedef struct {
    lv_obj_t *eyes, *mouth, *arm, *extras, *cape;
    lv_timer_t *timer;
    mood_t mood;
    int talk;          // -1 not talking
    int blink_left;    // ticks until next blink
    int blink_hold;    // ticks the eyes stay closed
    int wave_frame;
    int extra_phase;
    int cape_frame;
} char_state_t;

#define TICK_MS 120

static void set_img(lv_obj_t *img, const char *name)
{
    const lv_image_dsc_t *d = asset_get(name);
    if (!d) {
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_image_set_src(img, d);
    int x, y;
    if (asset_pos(name, &x, &y)) {
        lv_obj_set_pos(img, x, y);
    }
    lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
}

static const char *eyes_for(mood_t m)
{
    switch (m) {
    case MOOD_HAPPY: return "char/eyes_happy";
    case MOOD_EXCITED: return "char/eyes_sparkle";
    case MOOD_SLEEPY: return "char/eyes_closed";
    default: return "char/eyes_open";
    }
}

static const char *mouth_for(const char_state_t *s)
{
    if (s->talk >= 0) {
        static const char *const talk[] = {"char/mouth_closed", "char/mouth_half", "char/mouth_open"};
        return talk[s->talk > 2 ? 2 : s->talk];
    }
    switch (s->mood) {
    case MOOD_HAPPY:
    case MOOD_EXCITED:
    case MOOD_WAVE: return "char/mouth_smile";
    case MOOD_SHRUG: return HERO ? "char/mouth_half" : "char/mouth_closed";
    default: return "char/mouth_closed";
    }
}

// floating hearts / sparkles / zzz: a few small images drifting up and fading, restarted in turn
static void extra_anim_y(void *obj, int32_t v) { lv_obj_set_y(obj, v); }
static void extra_anim_opa(void *obj, int32_t v) { lv_obj_set_style_opa(obj, v, 0); }

static void launch_extra(lv_obj_t *img, int x, int y0)
{
    lv_obj_set_x(img, x);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, img);
    lv_anim_set_exec_cb(&a, extra_anim_y);
    lv_anim_set_values(&a, y0, y0 - 70);
    lv_anim_set_duration(&a, 1800);
    lv_anim_start(&a);
    lv_anim_set_exec_cb(&a, extra_anim_opa);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_start(&a);
}

static void tick(lv_timer_t *t)
{
    lv_obj_t *ch = lv_timer_get_user_data(t);
    char_state_t *s = lv_obj_get_user_data(ch);

    // blinking (only with open eyes)
    if (s->mood == MOOD_IDLE || s->mood == MOOD_WAVE || s->mood == MOOD_SHRUG) {
        if (s->blink_hold > 0) {
            if (--s->blink_hold == 0) {
                set_img(s->eyes, eyes_for(s->mood));
            }
        } else if (--s->blink_left <= 0) {
            set_img(s->eyes, "char/eyes_closed");
            s->blink_hold = 1;
            s->blink_left = 20 + rand() % 25;
        }
    }

    // waving arm
    if (s->mood == MOOD_EXCITED || s->mood == MOOD_WAVE) {
        static const char *const frames[] = {"char/arm_wave_1", "char/arm_wave_2", "char/arm_wave_3", "char/arm_wave_2"};
        s->wave_frame = (s->wave_frame + 1) % 4;
        set_img(s->arm, frames[s->wave_frame]);
    }

    // extras: one new floating item every ~0.7 s
    const char *extra = s->mood == MOOD_HAPPY ? EXTRA_HAPPY : s->mood == MOOD_EXCITED ? EXTRA_EXCITED
                                                              : s->mood == MOOD_SLEEPY  ? "char/zzz" : NULL;
    if (extra && ++s->extra_phase % 6 == 0) {
        uint32_t n = lv_obj_get_child_count(s->extras);
        lv_obj_t *img = lv_obj_get_child(s->extras, (s->extra_phase / 6) % n);
        lv_image_set_src(img, asset_get(extra));
        if (s->mood == MOOD_SLEEPY) {
            launch_extra(img, CHAR_W - 30, 30);
        } else {
            launch_extra(img, (s->extra_phase / 6) % 2 ? 4 + rand() % 30 : CHAR_W - 40 - rand() % 30, 60);
        }
    }

    // cape flutter: two frames, swapped every 3 ticks (~0.36 s); still while asleep
    if (s->cape && s->mood != MOOD_SLEEPY && ++s->cape_frame % 3 == 0) {
        set_img(s->cape, (s->cape_frame / 3) % 2 ? "char/cape_2" : "char/cape_1");
    }
}

static void breathe(void *obj, int32_t v) { lv_obj_set_style_translate_y(obj, v, 0); }

// up-and-down bob: gentle breathing, or (Hero Kid, Excited) a faster hover like he's about to take off
static void start_bob(lv_obj_t *ch, int32_t amp, uint32_t ms)
{
    lv_anim_delete(ch, breathe);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ch);
    lv_anim_set_exec_cb(&a, breathe);
    lv_anim_set_values(&a, 0, -amp);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_playback_duration(&a, ms);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

static void on_delete(lv_event_t *e)
{
    lv_obj_t *ch = lv_event_get_target(e);
    char_state_t *s = lv_obj_get_user_data(ch);
    if (s) {
        lv_timer_delete(s->timer);
        lv_free(s);
        lv_obj_set_user_data(ch, NULL);
    }
}

lv_obj_t *character_create(lv_obj_t *parent)
{
    lv_obj_t *ch = lv_obj_create(parent);
    lv_obj_remove_style_all(ch);
    lv_obj_set_size(ch, CHAR_W, CHAR_H);
    lv_obj_add_flag(ch, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_flag(ch, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    char_state_t *s = lv_malloc_zeroed(sizeof *s);
    s->talk = -1;
    s->blink_left = 15;
    lv_obj_set_user_data(ch, s);

    s->extras = lv_obj_create(ch);  // behind the body
    lv_obj_remove_style_all(s->extras);
    lv_obj_set_size(s->extras, CHAR_W, CHAR_H);
    lv_obj_add_flag(s->extras, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_flag(s->extras, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *img = lv_image_create(s->extras);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_opa(img, LV_OPA_TRANSP, 0);
    }
    if (HERO) {
        s->cape = asset_image(ch, "char/cape_1");  // behind the body
    }
    asset_image(ch, "char/body");
    s->eyes = asset_image(ch, "char/eyes_open");
    s->mouth = asset_image(ch, "char/mouth_closed");
    s->arm = lv_image_create(ch);
    lv_obj_remove_flag(s->arm, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s->arm, LV_OBJ_FLAG_HIDDEN);
    if (HERO) {
        lv_obj_move_foreground(s->extras);  // stars and bolts float in front of him
    }

    start_bob(ch, 4, 1600);

    s->timer = lv_timer_create(tick, TICK_MS, ch);
    lv_obj_add_event_cb(ch, on_delete, LV_EVENT_DELETE, NULL);
    return ch;
}

void character_set_mood(lv_obj_t *ch, mood_t mood)
{
    char_state_t *s = lv_obj_get_user_data(ch);
    s->mood = mood;
    s->blink_hold = 0;
    set_img(s->eyes, eyes_for(mood));
    set_img(s->mouth, mouth_for(s));
    if (HERO) {
        if (mood == MOOD_EXCITED) {
            start_bob(ch, 10, 450);
        } else {
            start_bob(ch, 4, 1600);
        }
    }
    if (mood == MOOD_SHRUG) {
        set_img(s->arm, "char/arms_shrug");
    } else if (HERO && mood == MOOD_HAPPY) {
        set_img(s->arm, "char/arm_fist_up");
    } else if (mood == MOOD_EXCITED || mood == MOOD_WAVE) {
        set_img(s->arm, "char/arm_wave_2");
    } else {
        lv_obj_add_flag(s->arm, LV_OBJ_FLAG_HIDDEN);
    }
}

void character_set_talk(lv_obj_t *ch, int level)
{
    char_state_t *s = lv_obj_get_user_data(ch);
    if (!s || s->talk == level) {
        return;
    }
    s->talk = level;
    set_img(s->mouth, mouth_for(s));
}
