#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"
#include "settings.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* ENGINE: luk okretaja sa skalom 0-7 i sjajem, vrsna oznaka, veliki okretaji,
 * stupanj prijenosa u krugu, brzina, voda i usis. Iznad SHIFT_RPM naslov
 * postaje crvena SHIFT kapsula, a iznad crvenog polja treperi. */

#define SCALE_R     166
#define SHIFT_RPM   6200
#define UPDATE_MS   33

static ui_ring_t s_ring;
static lv_obj_t *s_title;
static lv_obj_t *s_shift;
static lv_obj_t *s_tint;      /* crveni sjaj cijelog zaslona kod mijenjanja brzine */
static lv_obj_t *s_rpm_lbl;
static lv_obj_t *s_speed_lbl;
static lv_obj_t *s_gear_box;
static lv_obj_t *s_gear_lbl;
static lv_obj_t *s_water_lbl;
static lv_obj_t *s_intake_lbl;
static lv_obj_t *s_peak;
static lv_point_precise_t s_peak_pts[2];
static float s_peak_rpm;
static int s_shift_state = -1;

static float rpm_deg(float rpm)
{
    return UI_ARC_START + UI_ARC_SPAN * rpm / VDATA_RPM_MAX;
}

static void scale_create(lv_obj_t *scr)
{
    static lv_point_precise_t pts[2 * (VDATA_RPM_MAX / 500) + 2][2];
    int n = 0;
    for (int rpm = 0; rpm <= VDATA_RPM_MAX; rpm += 500) {
        const bool major = (rpm % 1000) == 0;
        const bool red = rpm >= VDATA_RPM_RED;
        ui_tick(scr, pts[n++], rpm_deg(rpm), major ? 181 : 187, 192, major ? 3 : 2,
                red ? UI_RED : (major ? UI_SUB : UI_DIM));
        if (major) {
            const float a = rpm_deg(rpm) * 3.14159265f / 180.0f;
            lv_obj_t *l = ui_label(scr, &font_txt_b, red ? UI_RED : UI_SUB, "",
                                   (int32_t)lroundf(SCALE_R * sinf(a)),
                                   (int32_t)lroundf(-SCALE_R * cosf(a)));
            lv_label_set_text_fmt(l, "%d", rpm / 1000);
        }
    }
}

static void shift_set(int st)
{
    /* 0 normalno, 1 SHIFT, 2 SHIFT pun crveni (treperi iznad crvenog polja) */
    if (st == s_shift_state) {
        return;
    }
    s_shift_state = st;
    if (st == 0) {
        lv_obj_add_flag(s_shift, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_title, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_title, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_shift, LV_OBJ_FLAG_HIDDEN);
        ui_chip_style(s_shift, st == 2 ? UI_TEXT : UI_RED, UI_RED, st == 2 ? LV_OPA_COVER : LV_OPA_TRANSP, UI_RED);
    }
    lv_obj_set_style_border_color(s_gear_box, lv_color_hex(st ? UI_RED : UI_BLUE), 0);
    lv_obj_set_style_bg_opa(s_gear_box, st == 2 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(s_rpm_lbl, lv_color_hex(st ? UI_RED : UI_TEXT), 0);
    /* cijeli zaslon zasja crveno: blago kod SHIFT, jako treperi u crvenom polju */
    if (st == 0) {
        lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_opa(s_tint, st == 2 ? 120 : 45, 0);
    }
}

static void gauge_update(lv_timer_t *t)
{
    (void)t;
    const vdata_t *v = &g_vdata;

    ui_ring_set(&s_ring, v->rpm / VDATA_RPM_MAX);

    if (v->rpm > s_peak_rpm) {
        s_peak_rpm = v->rpm > VDATA_RPM_MAX ? VDATA_RPM_MAX : v->rpm;
        ui_tick_place(s_peak, s_peak_pts, rpm_deg(s_peak_rpm), UI_SEG_R_IN - 6, UI_SEG_R_OUT + 3, 3);
        lv_obj_remove_flag(s_peak, LV_OBJ_FLAG_HIDDEN);
    }

    lv_label_set_text_fmt(s_rpm_lbl, "%d", ((int)v->rpm / 10) * 10);
    lv_label_set_text_fmt(s_speed_lbl, "%d", (int)lroundf(v->speed_kmh));
    if (v->gear <= 0) {
        lv_label_set_text(s_gear_lbl, "N");
    } else {
        lv_label_set_text_fmt(s_gear_lbl, "%d", v->gear);
    }
    lv_label_set_text_fmt(s_water_lbl, "%d\xC2\xB0", (int)lroundf(v->coolant_c));
    lv_label_set_text_fmt(s_intake_lbl, "%d\xC2\xB0", (int)lroundf(v->intake_c));

    /* hladan motor: SHIFT ranije (postavlja se u aplikaciji) */
    const bool cold = v->oil_c < g_settings.cold_oil;
    const float shift = cold ? g_settings.shift_cold : g_settings.shift_rpm;
    const float flash = cold ? shift + 500.0f : (float)VDATA_RPM_RED;
    if (v->rpm >= flash) {
        shift_set(((lv_tick_get() / 100) & 1) ? 2 : 1);
    } else if (v->rpm >= shift) {
        shift_set(1);
    } else {
        shift_set(0);
    }
}

lv_obj_t *ui_gauge_create(void)
{
    lv_obj_t *scr = ui_screen();

    s_tint = lv_obj_create(scr);
    lv_obj_remove_style_all(s_tint);
    lv_obj_set_size(s_tint, 466, 466);
    lv_obj_center(s_tint);
    lv_obj_set_style_bg_color(s_tint, lv_color_hex(0xB0000C), 0);
    lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);

    ui_ring_std(&s_ring, scr, (float)VDATA_RPM_RED / VDATA_RPM_MAX);
    scale_create(scr);

    s_peak = ui_tick(scr, s_peak_pts, UI_ARC_START, UI_SEG_R_IN - 6, UI_SEG_R_OUT + 3, 3, UI_TEXT);
    lv_obj_add_flag(s_peak, LV_OBJ_FLAG_HIDDEN);

    s_title = ui_title(scr, IC_CAR, "ENGINE");
    s_shift = ui_chip(scr, 0, UI_TITLE_Y, 138, 38, &font_txt_b, IC_UP " SHIFT");
    lv_obj_add_flag(s_shift, LV_OBJ_FLAG_HIDDEN);

    /* Okretaji */
    s_rpm_lbl = ui_label(scr, &font_num_xl, UI_TEXT, "0", 0, UI_VALUE_Y + 2);
    lv_obj_t *u = ui_label(scr, &font_txt, UI_SUB, "RPM", 0, UI_UNIT_Y + 2);
    lv_obj_set_style_text_letter_space(u, 3, 0);

    /* Stupanj prijenosa u krugu */
    s_gear_box = lv_obj_create(scr);
    lv_obj_remove_style_all(s_gear_box);
    lv_obj_set_size(s_gear_box, 92, 100);
    lv_obj_set_style_radius(s_gear_box, 22, 0);
    lv_obj_set_style_border_width(s_gear_box, 4, 0);
    lv_obj_set_style_border_color(s_gear_box, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_bg_color(s_gear_box, lv_color_hex(UI_RED), 0);
    lv_obj_set_style_bg_opa(s_gear_box, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(s_gear_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(s_gear_box, LV_ALIGN_CENTER, 0, 72);
    s_gear_lbl = lv_label_create(s_gear_box);
    lv_obj_set_style_text_font(s_gear_lbl, &font_num_l, 0);
    lv_obj_set_style_text_color(s_gear_lbl, lv_color_hex(UI_TEXT), 0);
    lv_label_set_text(s_gear_lbl, "N");
    lv_obj_center(s_gear_lbl);

    /* Brzina lijevo, voda desno, usis dolje */
    s_speed_lbl = ui_stat(scr, -106, 52, IC_SPEED, "KM/H");
    s_water_lbl = ui_stat(scr, 106, 52, IC_WATER, "WATER");
    s_intake_lbl = ui_stat(scr, 0, 150, IC_AIR, "INTAKE");

    gauge_update(NULL);
    lv_timer_create(gauge_update, UPDATE_MS, NULL);
    return scr;
}
