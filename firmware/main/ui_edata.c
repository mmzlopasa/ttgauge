#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>

/* LIVE DATA: procijenjeni moment i snaga, traka opterecenja,
 * te paljenje, protok zraka, papucica i napon. */

#define UPDATE_MS 100
#define BAR_W     250

static lv_obj_t *s_torque;
static lv_obj_t *s_power;
static lv_obj_t *s_bar;
static lv_obj_t *s_ign, *s_maf, *s_pedal, *s_batt;

static void edata_update(lv_timer_t *t)
{
    (void)t;
    const vdata_t *v = &g_vdata;
    char b[16];
    const float tq = v->torque_nm > 0 ? v->torque_nm : 0.0f;
    lv_label_set_text_fmt(s_torque, "%d", (int)lroundf(tq));
    const int ps = (int)lroundf(tq * v->rpm / 7023.5f);  /* metricke konjske snage (KS) */
    lv_label_set_text_fmt(s_power, "NM    %d KS", ps);

    int w = (int)lroundf(BAR_W * v->load_pct / 100.0f);
    if (w < 4) {
        w = 4;
    } else if (w > BAR_W) {
        w = BAR_W;
    }
    lv_obj_set_width(s_bar, w);

    ui_fmt_fixed(b, sizeof(b), v->ign_deg, 1, false);
    lv_label_set_text_fmt(s_ign, "%s\xC2\xB0", b);
    ui_fmt_fixed(b, sizeof(b), v->maf_gs, 0, false);
    lv_label_set_text(s_maf, b);
    lv_label_set_text_fmt(s_pedal, "%d%%", (int)lroundf(v->pedal_pct));
    ui_fmt_fixed(b, sizeof(b), v->battery_v, 1, false);
    lv_label_set_text_fmt(s_batt, "%sV", b);
}

lv_obj_t *ui_edata_create(void)
{
    lv_obj_t *scr = ui_screen();
    ui_title(scr, IC_TUNE, "LIVE DATA");

    s_torque = ui_label(scr, &font_num_xl, UI_TEXT, "0", 0, UI_VALUE_Y);
    s_power = ui_label(scr, &font_txt, UI_SUB, "", 0, UI_UNIT_Y);
    lv_obj_set_style_text_letter_space(s_power, 2, 0);

    /* Traka opterecenja */
    lv_obj_t *track = lv_obj_create(scr);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, BAR_W, 6);
    lv_obj_set_style_radius(track, 3, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(UI_LINE), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_remove_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, 22);
    s_bar = lv_obj_create(track);
    lv_obj_remove_style_all(s_bar);
    lv_obj_set_size(s_bar, 4, 6);
    lv_obj_set_style_radius(s_bar, 3, 0);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_bg_grad_color(s_bar, lv_color_hex(UI_BLUE_LIGHT), 0);
    lv_obj_set_style_bg_grad_dir(s_bar, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(s_bar, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *ll = ui_label(scr, &font_txt, UI_DIM, "LOAD", -BAR_W / 2 - 24, 22);
    (void)ll;

    /* 2 x 2 podaci */
    s_ign = ui_stat(scr, -82, 60, IC_BOLT, "IGNITION");
    s_maf = ui_stat(scr, 82, 60, IC_AIR, "AIR G/S");
    s_pedal = ui_stat(scr, -82, 132, IC_SPEED, "PEDAL");
    s_batt = ui_stat(scr, 82, 132, IC_BATTERY, "BATTERY");
    ui_hline(scr, 0, 114, 250, UI_LINE);

    edata_update(NULL);
    lv_timer_create(edata_update, UPDATE_MS, NULL);
    return scr;
}
