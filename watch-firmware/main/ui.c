#include "ui.h"

#include <stdio.h>

#include "bsp/esp-bsp.h"
#include "clip_name.h"
#include "lvgl.h"

LV_FONT_DECLARE(font_baloo_150);
LV_FONT_DECLARE(font_baloo_64);
LV_FONT_DECLARE(font_baloo_44);

#define C_PURPLE lv_color_hex(0xA78BFA)
#define C_PINK   lv_color_hex(0xF472B6)
#define C_GOLD   lv_color_hex(0xFBBF24)
#define C_GREEN  lv_color_hex(0x22C55E)
#define C_SKIN   lv_color_hex(0xFDE2E4)
#define C_MOUTH  lv_color_hex(0xBE185D)
#define C_DIM    lv_color_hex(0x3F3A4D)

static lv_obj_t *s_clock_scr, *s_setup_scr;
static lv_obj_t *s_digits, *s_face, *s_mouth, *s_batt, *s_batt_fill, *s_bolt;
static ui_tap_cb_t s_tap_cb;
static int s_shown_h = -1, s_shown_m = -1;
static bool s_shown_valid;

static void lock(void) { bsp_display_lock(UINT32_MAX); }
static void unlock(void) { bsp_display_unlock(); }

static lv_obj_t *black_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static lv_obj_t *circle(lv_obj_t *parent, int d, lv_color_t c)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void clock_clicked(lv_event_t *e)
{
    if (s_tap_cb) {
        s_tap_cb();
    }
}

static void build_clock(void)
{
    s_clock_scr = black_screen();
    lv_obj_add_event_cb(s_clock_scr, clock_clicked, LV_EVENT_CLICKED, NULL);

    s_digits = lv_label_create(s_clock_scr);
    lv_obj_set_style_text_font(s_digits, &font_baloo_150, 0);
    lv_obj_set_style_text_color(s_digits, lv_color_white(), 0);
    lv_label_set_text(s_digits, "");
    lv_obj_align(s_digits, LV_ALIGN_CENTER, 0, -55);

    // placeholder character (milestone 3 replaces it with the princess art)
    s_face = circle(s_clock_scr, 120, C_SKIN);
    lv_obj_align(s_face, LV_ALIGN_CENTER, 0, 120);
    lv_obj_t *hair = circle(s_face, 120, C_PURPLE);
    lv_obj_set_size(hair, 120, 44);
    lv_obj_set_style_radius(hair, 22, 0);
    lv_obj_align(hair, LV_ALIGN_TOP_MID, 0, 0);
    for (int i = -1; i <= 1; i += 2) {
        lv_obj_t *eye = circle(s_face, 16, lv_color_hex(0x2A2238));
        lv_obj_align(eye, LV_ALIGN_CENTER, i * 24, 6);
        lv_obj_t *cheek = circle(s_face, 18, lv_color_hex(0xF9A8D4));
        lv_obj_align(cheek, LV_ALIGN_CENTER, i * 38, 26);
    }
    s_mouth = circle(s_face, 22, C_MOUTH);
    lv_obj_set_height(s_mouth, 6);
    lv_obj_align(s_mouth, LV_ALIGN_CENTER, 0, 34);
    lv_obj_t *crown = circle(s_clock_scr, 30, C_GOLD);
    lv_obj_set_size(crown, 44, 18);
    lv_obj_set_style_radius(crown, 4, 0);
    lv_obj_align_to(crown, s_face, LV_ALIGN_OUT_TOP_MID, 0, 4);

    // battery: small outline + fill bar at the top
    s_batt = lv_obj_create(s_clock_scr);
    lv_obj_set_size(s_batt, 36, 16);
    lv_obj_set_style_bg_opa(s_batt, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(s_batt, C_DIM, 0);
    lv_obj_set_style_border_width(s_batt, 2, 0);
    lv_obj_set_style_radius(s_batt, 4, 0);
    lv_obj_set_style_pad_all(s_batt, 2, 0);
    lv_obj_remove_flag(s_batt, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(s_batt, LV_ALIGN_TOP_MID, 0, 22);
    s_batt_fill = lv_obj_create(s_batt);
    lv_obj_set_style_border_width(s_batt_fill, 0, 0);
    lv_obj_set_style_radius(s_batt_fill, 2, 0);
    lv_obj_set_height(s_batt_fill, LV_PCT(100));
    lv_obj_remove_flag(s_batt_fill, LV_OBJ_FLAG_CLICKABLE);
    s_bolt = circle(s_clock_scr, 8, C_GOLD);
    lv_obj_align_to(s_bolt, s_batt, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
    lv_obj_add_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
}

static void build_setup(void)
{
    s_setup_scr = black_screen();
    // Wi-Fi symbol: three arcs and a dot, plus the network name for the parent
    for (int i = 0; i < 3; i++) {
        lv_obj_t *a = lv_arc_create(s_setup_scr);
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
    lv_obj_t *dot = circle(s_setup_scr, 26, C_GOLD);
    lv_obj_align(dot, LV_ALIGN_CENTER, 0, 30);
    lv_obj_t *name = lv_label_create(s_setup_scr);
    lv_obj_set_style_text_font(name, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(name, lv_color_white(), 0);
    lv_label_set_text(name, "Watch-Setup");
    lv_obj_align(name, LV_ALIGN_CENTER, 0, 120);
}

void ui_init(ui_tap_cb_t on_clock_tap)
{
    s_tap_cb = on_clock_tap;
    lock();
    build_clock();
    build_setup();
    unlock();
}

void ui_set_brightness(int percent)
{
    // the panel command shares the QSPI bus with LVGL flushes; never send it mid-flush
    lock();
    bsp_display_brightness_set(percent);
    unlock();
}

void ui_show_setup(void)
{
    lock();
    lv_screen_load(s_setup_scr);
    unlock();
}

void ui_show_clock(void)
{
    lock();
    lv_screen_load(s_clock_scr);
    unlock();
}

void ui_update_clock(bool valid, int hour24, int minute)
{
    if (valid == s_shown_valid && hour24 == s_shown_h && minute == s_shown_m) {
        return;
    }
    s_shown_valid = valid;
    s_shown_h = hour24;
    s_shown_m = minute;
    char buf[8];
    if (valid) {
        snprintf(buf, sizeof buf, "%d:%02d", clip_hour12(hour24), minute);  // no leading zero, no AM/PM
    } else {
        snprintf(buf, sizeof buf, ":");
    }
    lock();
    lv_label_set_text(s_digits, buf);
    unlock();
}

void ui_update_battery(int percent, bool charging)
{
    if (percent < 0) {
        percent = 0;
    }
    lock();
    lv_obj_set_width(s_batt_fill, LV_MAX(2, (28 * percent) / 100));
    lv_obj_set_style_bg_color(s_batt_fill, percent < 15 ? C_PINK : (charging ? C_GREEN : C_DIM), 0);
    if (charging) {
        lv_obj_remove_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_bolt, LV_OBJ_FLAG_HIDDEN);
    }
    unlock();
}

void ui_set_speaking(bool speaking, float level)
{
    // placeholder talking mouth: closed / half / open from the audio level
    int h = 6;
    if (speaking) {
        h = level > 0.45f ? 20 : (level > 0.15f ? 12 : 6);
    }
    lock();
    if (lv_obj_get_height(s_mouth) != h) {
        lv_obj_set_height(s_mouth, h);
        lv_obj_align(s_mouth, LV_ALIGN_CENTER, 0, 34);
    }
    unlock();
}
