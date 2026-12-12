#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "bsp/esp-bsp.h"
#include "character.h"
#include "clip_name.h"
#include "lvgl.h"

LV_FONT_DECLARE(font_baloo_150);
LV_FONT_DECLARE(font_baloo_64);
LV_FONT_DECLARE(font_baloo_44);

#define C_PURPLE  lv_color_hex(0xA78BFA)
#define C_PURPLE2 lv_color_hex(0x7C3AED)
#define C_PINK    lv_color_hex(0xF472B6)
#define C_GOLD    lv_color_hex(0xFBBF24)
#define C_GREEN   lv_color_hex(0x22C55E)
#define C_DIM     lv_color_hex(0x3F3A4D)
#define C_NIGHT   lv_color_hex(0x5B4B8A)
#define C_SLOT    lv_color_hex(0x1E1B29)

typedef enum { SCR_NONE, SCR_SETUP, SCR_CLOCK, SCR_NOW, SCR_DOING, SCR_DONE, SCR_SKIPPED, SCR_MISSED, SCR_STICKERS, SCR_CONTROLS } scr_t;

static ui_callbacks_t s_cb;
static scr_t s_kind;
// widgets of the current screen (NULL when the screen has none)
static lv_obj_t *s_night_img;
static lv_obj_t *s_scr, *s_digits, *s_char, *s_batt_fill, *s_bolt, *s_ring, *s_badge;
static lv_timer_t *s_scr_timer;
static int s_doing_total = 1;
// state that survives screen rebuilds
static int s_shown_h = -1, s_shown_m = -1;
static bool s_shown_valid, s_night;
static int s_batt_pct = -1;
static bool s_batt_charging;
static char s_soon_icon[24];
static char s_bl_icons[UI_BACKLOG_MAX][24];  // icon names are short (see tasks.json)
static int s_bl_n;
static lv_obj_t *s_bl_obj[UI_BACKLOG_MAX];
static uint8_t s_stickers[STICKER_COUNT];
static bool s_gesture;

static void lock(void) { bsp_display_lock(UINT32_MAX); }
static void unlock(void) { bsp_display_unlock(); }

static void anim_scale(void *o, int32_t v) { lv_obj_set_style_transform_scale(o, v, 0); }
static void anim_img_scale(void *o, int32_t v) { lv_image_set_scale(o, v); }
static void anim_x(void *o, int32_t v) { lv_obj_set_style_translate_x(o, v, 0); }
static void anim_y(void *o, int32_t v) { lv_obj_set_style_translate_y(o, v, 0); }
static void anim_opa(void *o, int32_t v) { lv_obj_set_style_opa(o, v, 0); }

static void anim(lv_obj_t *o, lv_anim_exec_xcb_t cb, int from, int to, int ms, int delay, int repeat,
                 lv_anim_path_cb_t path)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_delay(&a, delay);
    if (repeat) {
        lv_anim_set_playback_duration(&a, ms);
        lv_anim_set_repeat_count(&a, repeat < 0 ? LV_ANIM_REPEAT_INFINITE : repeat);
    }
    lv_anim_set_path_cb(&a, path ? path : lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *circle(lv_obj_t *parent, int d, lv_color_t c)
{
    lv_obj_t *o = plain(parent);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

// a single image (not a canvas part): ignore its canvas offset, align like any widget
static lv_obj_t *picture(lv_obj_t *parent, const char *name)
{
    lv_obj_t *img = asset_image(parent, name);
    lv_obj_set_pos(img, 0, 0);
    return img;
}

static lv_obj_t *character_at(lv_obj_t *parent, lv_align_t align, int x, int y, mood_t mood)
{
    s_char = character_create(parent);
    lv_obj_align(s_char, align, x, y);
    character_set_mood(s_char, mood);
    return s_char;
}

// Start a new screen: forget the old screen's widgets; it is deleted after the fade.
static lv_obj_t *begin_screen(scr_t kind)
{
    if (s_scr_timer) {
        lv_timer_delete(s_scr_timer);
        s_scr_timer = NULL;
    }
    s_digits = s_char = s_batt_fill = s_bolt = s_ring = s_badge = s_night_img = NULL;
    memset(s_bl_obj, 0, sizeof s_bl_obj);
    s_shown_h = s_shown_m = -1;
    s_kind = kind;
    lv_obj_t *scr = lv_obj_create(NULL);
    s_scr = scr;
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static void end_screen(lv_obj_t *scr)
{
    lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_FADE_IN, 250, 0, true);
}

static lv_obj_t *digits(lv_obj_t *parent, const lv_font_t *font, lv_align_t align, int y)
{
    s_digits = lv_label_create(parent);
    lv_obj_set_style_text_font(s_digits, font, 0);
    lv_obj_set_style_text_color(s_digits, s_night ? C_NIGHT : lv_color_white(), 0);
    lv_label_set_text(s_digits, "");
    lv_obj_align(s_digits, align, 0, y);
    return s_digits;
}

static void apply_battery(void)
{
    if (!s_batt_fill || s_batt_pct < 0) {
        return;
    }
    lv_obj_set_width(s_batt_fill, LV_MAX(2, (28 * s_batt_pct) / 100));
    lv_obj_set_style_bg_color(s_batt_fill, s_batt_pct < 15 ? C_PINK : (s_batt_charging ? C_GREEN : C_DIM), 0);
    if (s_batt_charging) {
        lv_obj_remove_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
    }
}

static void battery(lv_obj_t *scr)
{
    lv_obj_t *b = plain(scr);
    lv_obj_set_size(b, 36, 16);
    lv_obj_set_style_border_color(b, C_DIM, 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_radius(b, 4, 0);
    lv_obj_set_style_pad_all(b, 2, 0);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 22);
    s_batt_fill = plain(b);
    lv_obj_set_style_bg_opa(s_batt_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_batt_fill, 2, 0);
    lv_obj_set_height(s_batt_fill, LV_PCT(100));
    s_bolt = circle(scr, 8, C_GOLD);
    lv_obj_align_to(s_bolt, b, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
    lv_obj_add_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
    apply_battery();
}

// ------------------------------------------------------------------ clock

static void show_stickers(void);
static void show_controls(void);

static void clock_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_gesture = false;
    } else if (code == LV_EVENT_GESTURE) {
        s_gesture = true;
        if (lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_LEFT) {
            lv_indev_wait_release(lv_indev_active());
            show_controls();
        }
    } else if (code == LV_EVENT_SHORT_CLICKED && !s_gesture && s_cb.on_clock_tap) {
        s_cb.on_clock_tap();
    }
}

static void soon_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_gesture = false;
    } else if (code == LV_EVENT_SHORT_CLICKED && !s_gesture && s_cb.on_now_tap) {
        s_cb.on_now_tap();
    }
}

static void apply_soon(void)
{
    if (s_kind != SCR_CLOCK) {
        return;
    }
    if (s_badge) {
        lv_obj_delete(s_badge);
        s_badge = NULL;
    }
    if (!s_soon_icon[0]) {
        return;
    }
    char name[40];
    snprintf(name, sizeof name, "icon_s/%s", s_soon_icon);
    s_badge = circle(s_scr, 96, lv_color_hex(0x2E1065));
    // tapping it starts the task early
    lv_obj_add_flag(s_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_badge, 12);
    lv_obj_add_event_cb(s_badge, soon_event, LV_EVENT_ALL, NULL);
    lv_obj_set_style_border_color(s_badge, C_GOLD, 0);
    lv_obj_set_style_border_width(s_badge, 4, 0);
    lv_obj_center(picture(s_badge, name));
    lv_obj_align(s_badge, LV_ALIGN_CENTER, 140, 105);
    lv_obj_set_style_transform_pivot_x(s_badge, 48, 0);
    lv_obj_set_style_transform_pivot_y(s_badge, 48, 0);
    anim(s_badge, anim_scale, 256, 290, 700, 0, -1, NULL);
}

static void backlog_clicked(lv_event_t *e)
{
    if (!s_gesture && s_cb.on_backlog) {
        s_cb.on_backlog((int)(intptr_t)lv_event_get_user_data(e));
    }
}

static void backlog_pressed(lv_event_t *e) { s_gesture = false; }

// unfinished tasks: pink-ringed icons on the left of the princess (the "soon" badge is on the right)
static void apply_backlog(void)
{
    if (s_kind != SCR_CLOCK) {
        return;
    }
    static const int16_t pos[UI_BACKLOG_MAX][2] = {{-140, 105}, {-182, 25}, {182, 25}};
    for (int i = 0; i < UI_BACKLOG_MAX; i++) {
        if (s_bl_obj[i]) {
            lv_obj_delete(s_bl_obj[i]);
            s_bl_obj[i] = NULL;
        }
    }
    for (int i = 0; i < s_bl_n; i++) {
        char name[80];
        snprintf(name, sizeof name, "icon_s/%s", s_bl_icons[i]);
        lv_obj_t *b = circle(s_scr, 84, lv_color_hex(0x2E1065));
        lv_obj_set_style_border_color(b, C_PINK, 0);
        lv_obj_set_style_border_width(b, 4, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(b, 10);
        lv_obj_set_style_transform_pivot_x(b, 42, 0);
        lv_obj_set_style_transform_pivot_y(b, 42, 0);
        lv_obj_set_style_transform_scale(b, 230, LV_STATE_PRESSED);
        lv_obj_t *img = picture(b, name);
        lv_image_set_scale(img, 230);  // icon_s is sized for the 96 px badge
        lv_obj_center(img);
        // the newest is the one most likely to be done next: first slot
        int slot = s_bl_n - 1 - i;
        lv_obj_align(b, LV_ALIGN_CENTER, pos[slot][0], pos[slot][1]);
        lv_obj_add_event_cb(b, backlog_pressed, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(b, backlog_clicked, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        s_bl_obj[i] = b;
    }
}

static void build_clock(void)
{
    lv_obj_t *scr = begin_screen(SCR_CLOCK);
    lv_obj_add_event_cb(scr, clock_event, LV_EVENT_ALL, NULL);
    battery(scr);
    digits(scr, &font_baloo_150, LV_ALIGN_CENTER, -75);
    character_at(scr, LV_ALIGN_BOTTOM_MID, 0, -8, s_night ? MOOD_SLEEPY : MOOD_IDLE);
    apply_soon();
    apply_backlog();
    end_screen(scr);
}

// ------------------------------------------------------------------ setup

static void build_setup(void)
{
    lv_obj_t *scr = begin_screen(SCR_SETUP);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *a = lv_arc_create(scr);
        int d = 90 + i * 70;
        lv_obj_set_size(a, d, d);
        lv_arc_set_bg_angles(a, 225, 315);
        lv_arc_set_value(a, 0);
        lv_obj_remove_style(a, NULL, LV_PART_KNOB);
        lv_obj_set_style_arc_color(a, i == 1 ? C_PINK : C_PURPLE, LV_PART_MAIN);
        lv_obj_set_style_arc_width(a, 16, LV_PART_MAIN);
        lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
        lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(a, LV_ALIGN_CENTER, 0, 40);
    }
    lv_obj_align(circle(scr, 26, C_GOLD), LV_ALIGN_CENTER, 0, 30);
    lv_obj_t *name = lv_label_create(scr);  // for the parent, who has to find this network name
    lv_obj_set_style_text_font(name, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(name, lv_color_white(), 0);
    lv_label_set_text(name, "Watch-Setup");
    lv_obj_align(name, LV_ALIGN_CENTER, 0, 120);
    end_screen(scr);
}

// ------------------------------------------------------------------ task screens

static void now_clicked(lv_event_t *e)
{
    if (s_cb.on_now_tap) {
        s_cb.on_now_tap();
    }
}

static lv_obj_t *big_icon(lv_obj_t *parent, const char *icon, int y)
{
    char name[40];
    snprintf(name, sizeof name, "icon/%s", icon);
    lv_obj_t *img = picture(parent, name);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, y);
    return img;
}

static void build_now(const char *icon)
{
    lv_obj_t *scr = begin_screen(SCR_NOW);
    lv_obj_add_event_cb(scr, now_clicked, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t *halo = circle(scr, 210, lv_color_hex(0x2E1065));
    lv_obj_set_style_border_color(halo, C_GOLD, 0);
    lv_obj_set_style_border_width(halo, 8, 0);
    lv_obj_align(halo, LV_ALIGN_CENTER, 0, -70);
    lv_obj_set_style_transform_pivot_x(halo, 105, 0);
    lv_obj_set_style_transform_pivot_y(halo, 105, 0);
    anim(halo, anim_scale, 256, 280, 600, 0, -1, NULL);
    big_icon(scr, icon, -70);
    character_at(scr, LV_ALIGN_BOTTOM_MID, 0, 40, MOOD_EXCITED);
    end_screen(scr);
}

static void btn_event(lv_event_t *e)
{
    void (*cb)(void) = lv_event_get_user_data(e);
    if (cb) {
        cb();
    }
}

static void round_button(lv_obj_t *scr, lv_color_t c, const char *img, int x, void (*cb)(void))
{
    lv_obj_t *b = circle(scr, 104, c);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 14);
    lv_obj_set_style_transform_scale(b, 230, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_x(b, 52, 0);
    lv_obj_set_style_transform_pivot_y(b, 52, 0);
    lv_obj_center(picture(b, img));
    lv_obj_align(b, LV_ALIGN_CENTER, x, 128);
    lv_obj_add_event_cb(b, btn_event, LV_EVENT_SHORT_CLICKED, cb);
}

static void tap_time(lv_event_t *e)
{
    if (s_cb.on_clock_tap) {
        s_cb.on_clock_tap();
    }
}

static void build_doing(const char *icon, int total_s)
{
    lv_obj_t *scr = begin_screen(SCR_DOING);
    lv_obj_add_event_cb(scr, tap_time, LV_EVENT_SHORT_CLICKED, NULL);  // tap outside the buttons: ignored by the app (the power button speaks the time)
    s_doing_total = total_s > 0 ? total_s : 1;
    s_ring = lv_arc_create(scr);
    lv_obj_set_size(s_ring, 452, 452);
    lv_obj_center(s_ring);
    lv_arc_set_rotation(s_ring, 270);
    lv_arc_set_bg_angles(s_ring, 0, 360);
    lv_arc_set_range(s_ring, 0, 1000);
    lv_arc_set_value(s_ring, 1000);
    lv_obj_remove_style(s_ring, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_ring, 22, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_ring, 22, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(0x221C33), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ring, C_PURPLE, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_ring, true, LV_PART_INDICATOR);
    digits(scr, &font_baloo_44, LV_ALIGN_TOP_MID, 40);
    big_icon(scr, icon, -30);
    round_button(scr, C_GREEN, "ui/check", -70, s_cb.on_done);
    round_button(scr, C_DIM, "ui/skip", 70, s_cb.on_skip);
    end_screen(scr);
}

static void confetti(lv_obj_t *scr, int delay)
{
#if CONFIG_WATCH_EDITION_BOY
    static const uint32_t colors[] = {0xFACC15, 0xDC2626, 0x2563EB, 0x22C55E, 0x60A5FA, 0xF97316};
#else
    static const uint32_t colors[] = {0xFBBF24, 0xF472B6, 0xA78BFA, 0x22C55E, 0x60A5FA, 0xFB923C};
#endif
    for (int i = 0; i < 14; i++) {
        lv_obj_t *c = plain(scr);
        lv_obj_set_size(c, 12, 7 + (i % 3) * 3);
        lv_obj_set_style_radius(c, 3, 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(colors[i % 6]), 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_align(c, LV_ALIGN_CENTER, 0, -40);
        lv_obj_set_style_opa(c, LV_OPA_TRANSP, 0);
        // fly outwards on a fan of directions
        static const int8_t dx[] = {-10, -8, -6, -3, 0, 3, 6, 8, 10, -9, 9, -5, 5, 0};
        static const int8_t dy[] = {-4, -8, -10, -11, -12, -11, -10, -8, -4, 2, 2, -6, -6, 4};
        anim(c, anim_x, 0, dx[i] * 18, 900, delay, 0, lv_anim_path_ease_out);
        anim(c, anim_y, 0, dy[i] * 15, 900, delay, 0, lv_anim_path_ease_out);
        anim(c, anim_opa, LV_OPA_COVER, LV_OPA_TRANSP, 900, delay, 0, lv_anim_path_ease_in);
    }
}

static void build_done(int sticker)
{
    lv_obj_t *scr = begin_screen(SCR_DONE);
    if (sticker < 0 || sticker >= STICKER_COUNT) {
        sticker = 0;
    }
    // the gift: box + lid, wiggles, the lid flies off, the sticker pops out
    lv_obj_t *gift = plain(scr);
    lv_obj_set_size(gift, 176, 200);
    lv_obj_add_flag(gift, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_align(gift, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *box = picture(gift, "ui/gift_box");
    lv_obj_align(box, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_t *lid = picture(gift, "ui/gift_lid");
    lv_obj_align(lid, LV_ALIGN_TOP_MID, 0, 18);
    anim(gift, anim_y, 300, 0, 500, 0, 0, lv_anim_path_overshoot);
    anim(gift, anim_x, -9, 9, 110, 600, 5, NULL);
    anim(lid, anim_y, 0, -320, 600, 1900, 0, lv_anim_path_ease_in);
    anim(box, anim_opa, LV_OPA_COVER, LV_OPA_TRANSP, 400, 2100, 0, NULL);

    char name[40];
    snprintf(name, sizeof name, "stk/%s", STICKER_NAMES[sticker]);
    lv_obj_t *stk = picture(scr, name);
    lv_obj_align(stk, LV_ALIGN_CENTER, 0, -40);
    lv_image_set_scale(stk, 0);
    anim(stk, anim_img_scale, 0, 256, 700, 2100, 0, lv_anim_path_overshoot);
    anim(stk, anim_y, 0, -50, 500, 3400, 0, NULL);
    confetti(scr, 2100);

    lv_obj_t *slot = plain(scr);  // slides the princess up without fighting her breathing animation
    lv_obj_set_size(slot, CHAR_W, CHAR_H);
    lv_obj_add_flag(slot, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_align(slot, LV_ALIGN_BOTTOM_MID, 0, 30);
    s_char = character_create(slot);
    character_set_mood(s_char, MOOD_HAPPY);
    lv_obj_set_style_translate_y(slot, 300, 0);
    anim(slot, anim_y, 300, 0, 600, 3300, 0, lv_anim_path_ease_out);
    end_screen(scr);
}

static void build_skipped(void)
{
    lv_obj_t *scr = begin_screen(SCR_SKIPPED);
    character_at(scr, LV_ALIGN_CENTER, 0, 20, MOOD_WAVE);
    end_screen(scr);
}

static void build_missed(const char *icon)
{
    lv_obj_t *scr = begin_screen(SCR_MISSED);
    if (icon) {
        char name[40];
        snprintf(name, sizeof name, "icon_s/%s", icon);
        lv_obj_t *img = picture(scr, name);
        lv_obj_set_style_opa(img, LV_OPA_50, 0);
        lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 50);
    }
    character_at(scr, LV_ALIGN_CENTER, 0, 40, MOOD_SHRUG);
    end_screen(scr);
}

// ------------------------------------------------------------------ sticker collection

static void back_to_clock_timer(lv_timer_t *t)
{
    s_scr_timer = NULL;  // one-shot: LVGL deletes it after this call (repeat count 1)
    build_clock();
}

static void stickers_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_GESTURE && lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_RIGHT) {
        lv_indev_wait_release(lv_indev_active());
        if (s_scr_timer) {
            lv_timer_delete(s_scr_timer);
            s_scr_timer = NULL;
        }
        build_clock();
    } else if (code == LV_EVENT_PRESSED && s_scr_timer) {
        lv_timer_reset(s_scr_timer);
    }
}

static void show_stickers(void)
{
    lv_obj_t *scr = begin_screen(SCR_STICKERS);
    lv_obj_add_event_cb(scr, stickers_event, LV_EVENT_ALL, NULL);
    lv_obj_t *grid = lv_obj_create(scr);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, 360, 466);
    lv_obj_center(grid);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(grid, 70, 0);
    lv_obj_set_style_pad_bottom(grid, 90, 0);
    lv_obj_set_style_pad_row(grid, 10, 0);
    lv_obj_set_style_pad_column(grid, 10, 0);
    lv_obj_add_event_cb(grid, stickers_event, LV_EVENT_ALL, NULL);
    for (int i = 0; i < STICKER_COUNT; i++) {
        lv_obj_t *slot = circle(grid, 78, C_SLOT);
        lv_obj_add_flag(slot, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_EVENT_BUBBLE);
        if (s_stickers[i]) {
            char name[40];
            snprintf(name, sizeof name, "stk_s/%s", STICKER_NAMES[i]);
            lv_obj_center(picture(slot, name));
            for (int k = 1; k < s_stickers[i] && k < 4; k++) {  // extra copies: little gold dots
                lv_obj_t *dot = circle(slot, 10, C_GOLD);
                lv_obj_align(dot, LV_ALIGN_BOTTOM_RIGHT, -2 - (k - 1) * 12, 0);
            }
        }
    }
    end_screen(scr);
    s_scr_timer = lv_timer_create(back_to_clock_timer, 20000, NULL);
    lv_timer_set_repeat_count(s_scr_timer, 1);
}

// ------------------------------------------------------------------ controls (no text: pictures only)

static void controls_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_GESTURE && lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_RIGHT) {
        lv_indev_wait_release(lv_indev_active());
        build_clock();
    } else if (code == LV_EVENT_PRESSED && s_scr_timer) {
        lv_timer_reset(s_scr_timer);
    }
}

static void ctrl_clicked(lv_event_t *e)
{
    intptr_t what = (intptr_t)lv_event_get_user_data(e);
    if (s_scr_timer) {
        lv_timer_reset(s_scr_timer);
    }
    if (what == 0 && s_cb.on_night_toggle) {
        s_cb.on_night_toggle();  // the app calls ui_set_night(), which swaps the icon
    } else if (what == 1) {
        show_stickers();
    } else if ((what == 2 || what == 3) && s_cb.on_volume) {
        s_cb.on_volume(what == 2 ? -10 : 10);
    }
}

static lv_obj_t *ctrl_button(lv_obj_t *scr, lv_color_t c, int x, int y, intptr_t what)
{
    lv_obj_t *b = circle(scr, 132, c);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_transform_scale(b, 230, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_x(b, 66, 0);
    lv_obj_set_style_transform_pivot_y(b, 66, 0);
    lv_obj_align(b, LV_ALIGN_CENTER, x, y);
    lv_obj_add_event_cb(b, ctrl_clicked, LV_EVENT_SHORT_CLICKED, (void *)what);
    return b;
}

static lv_obj_t *symbol(lv_obj_t *parent, const char *sym)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_set_style_transform_scale(l, 400, 0);
    lv_label_set_text(l, sym);
    lv_obj_center(l);
    return l;
}

static void set_night_icon(void)
{
    if (s_night_img) {
        lv_image_set_src(s_night_img, asset_get(s_night ? "stk_s/sun" : "icon_s/moon"));
    }
}

static void show_controls(void)
{
    lv_obj_t *scr = begin_screen(SCR_CONTROLS);
    lv_obj_add_event_cb(scr, controls_event, LV_EVENT_ALL, NULL);
    // top row: sleep on/off, stickers. bottom row: volume down, volume up
    lv_obj_t *b = ctrl_button(scr, lv_color_hex(0x2E1065), -76, -76, 0);
    s_night_img = picture(b, s_night ? "stk_s/sun" : "icon_s/moon");
    lv_obj_center(s_night_img);
    b = ctrl_button(scr, lv_color_hex(0x3B2A05), 76, -76, 1);
    lv_obj_center(picture(b, "stk_s/star"));
    b = ctrl_button(scr, C_DIM, -76, 76, 2);
    lv_obj_t *l = symbol(b, LV_SYMBOL_VOLUME_MID);
    lv_obj_set_style_text_color(l, C_PURPLE, 0);
    b = ctrl_button(scr, C_DIM, 76, 76, 3);
    symbol(b, LV_SYMBOL_VOLUME_MAX);
    end_screen(scr);
    s_scr_timer = lv_timer_create(back_to_clock_timer, 20000, NULL);
    lv_timer_set_repeat_count(s_scr_timer, 1);
}

// ------------------------------------------------------------------ public API

void ui_init(const ui_callbacks_t *cb)
{
    s_cb = *cb;
    // a press held longer than this is a grip, not a tap: buttons react to short clicks only
    lock();
    lv_indev_t *in = bsp_display_get_input_dev();
    if (in) {
        lv_indev_set_long_press_time(in, 600);
    }
    unlock();
}

void ui_set_brightness(int percent)
{
    // the panel command shares the QSPI bus with LVGL flushes; never send it mid-flush
    lock();
    bsp_display_brightness_set(percent);
    unlock();
}

static lv_obj_t *s_shield;
static bool s_drawing_paused;

// While the screen is dark, stop drawing to it: animations still tick, but no frame is rendered or
// sent over QSPI. Touch input keeps running, so a tap on the shield still wakes the screen.
// LVGL counts enable/disable calls, so this keeps them paired. Call with the LVGL lock held.
static void set_drawing(bool on)
{
    if (on == !s_drawing_paused) {
        return;
    }
    s_drawing_paused = !on;
    lv_display_enable_invalidation(NULL, on);
    if (on) {
        lv_obj_invalidate(lv_screen_active());  // redraw what changed while dark (clock digits, battery)
    }
}

static void shield_event(lv_event_t *e)
{
    (void)e;
    if (s_shield) {
        set_drawing(true);
        lv_obj_delete_async(s_shield);
        s_shield = NULL;
        if (s_cb.on_wake) {
            s_cb.on_wake();
        }
    }
}

void ui_set_screen_off(bool off)
{
    lock();
    if (off && !s_shield) {
        s_shield = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_shield);
        lv_obj_set_size(s_shield, LV_PCT(100), LV_PCT(100));
        lv_obj_add_flag(s_shield, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s_shield, shield_event, LV_EVENT_PRESSED, NULL);
        bsp_display_brightness_set(0);
        set_drawing(false);
    } else if (!off && s_shield) {
        set_drawing(true);
        lv_obj_delete(s_shield);
        s_shield = NULL;
    }
    unlock();
}

uint32_t ui_inactive_ms(void)
{
    lock();
    uint32_t ms = lv_display_get_inactive_time(NULL);
    unlock();
    return ms;
}

void ui_show_setup(void)
{
    lock();
    build_setup();
    unlock();
}

void ui_show_clock(void)
{
    lock();
    build_clock();
    unlock();
}

void ui_set_backlog(const char *const *icons, int n)
{
    lock();
    s_bl_n = n < 0 ? 0 : (n > UI_BACKLOG_MAX ? UI_BACKLOG_MAX : n);
    for (int i = 0; i < s_bl_n; i++) {
        snprintf(s_bl_icons[i], sizeof s_bl_icons[i], "%s", icons[i]);
    }
    apply_backlog();
    unlock();
}

void ui_set_soon(const char *icon)
{
    lock();
    snprintf(s_soon_icon, sizeof s_soon_icon, "%s", icon ? icon : "");
    apply_soon();
    unlock();
}

void ui_set_night(bool night)
{
    lock();
    if (night != s_night) {
        s_night = night;
        set_night_icon();
        if (s_kind == SCR_CLOCK) {
            if (s_digits) {
                lv_obj_set_style_text_color(s_digits, night ? C_NIGHT : lv_color_white(), 0);
            }
            if (s_char) {
                character_set_mood(s_char, night ? MOOD_SLEEPY : MOOD_IDLE);
            }
        }
    }
    unlock();
}

void ui_show_now(const char *icon)
{
    lock();
    build_now(icon);
    unlock();
}

void ui_show_doing(const char *icon, int total_s)
{
    lock();
    build_doing(icon, total_s);
    unlock();
}

void ui_update_doing(int remaining_s)
{
    lock();
    if (s_ring) {
        int v = remaining_s <= 0 ? 0 : (int)((int64_t)remaining_s * 1000 / s_doing_total);
        lv_arc_set_value(s_ring, v);
        lv_obj_set_style_arc_color(s_ring, v < 200 ? C_PINK : C_PURPLE, LV_PART_INDICATOR);
    }
    unlock();
}

void ui_show_done(int sticker)
{
    lock();
    build_done(sticker);
    unlock();
}

void ui_show_skipped(void)
{
    lock();
    build_skipped();
    unlock();
}

void ui_show_missed(const char *icon)
{
    lock();
    build_missed(icon);
    unlock();
}

void ui_set_sticker_counts(const uint8_t counts[STICKER_COUNT])
{
    lock();
    memcpy(s_stickers, counts, STICKER_COUNT);
    unlock();
}

void ui_update_clock(bool valid, int hour24, int minute)
{
    lock();
    if (s_digits && (valid != s_shown_valid || hour24 != s_shown_h || minute != s_shown_m)) {
        s_shown_valid = valid;
        s_shown_h = hour24;
        s_shown_m = minute;
        char buf[8];
        if (valid) {
            snprintf(buf, sizeof buf, "%d:%02d", clip_hour12(hour24), minute);  // no leading zero, no AM/PM
        } else {
            snprintf(buf, sizeof buf, ":");
        }
        lv_label_set_text(s_digits, buf);
    }
    unlock();
}

void ui_update_battery(int percent, bool charging)
{
    lock();
    s_batt_pct = percent < 0 ? 0 : percent;
    s_batt_charging = charging;
    apply_battery();
    unlock();
}

void ui_set_speaking(bool speaking, float level)
{
    int talk = -1;
    if (speaking) {
        talk = level > 0.45f ? 2 : (level > 0.15f ? 1 : 0);
    }
    lock();
    if (s_char) {
        character_set_talk(s_char, talk);
    }
    unlock();
}
