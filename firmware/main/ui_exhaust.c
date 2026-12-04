#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>
#include <stdio.h>

/* EXHAUST: temperatura katalizatora (OBD), traka 200-1000 C s oznakom vrha,
 * najtoplija tocka voznje, AFR i lambda. Zaslon postaje narancast pa crven. */

#define UPDATE_MS 100
#define BAR_W 300
#define BAR_H 14
#define T_LO 200.0f
#define T_HI 1000.0f
#define WARN_C 750.0f
#define HOT_C  880.0f

static lv_obj_t *s_scr;
static lv_obj_t *s_tint;
static lv_obj_t *s_temp, *s_bar, *s_peak_mark, *s_peak_lbl, *s_afr, *s_lambda, *s_state;
static float s_peak;
static int s_level = -1;

static void ex_update(lv_timer_t *t)
{
    (void)t;
    const float c = g_vdata.cat_c;
    if (c > s_peak) {
        s_peak = c;
    }
    if (lv_screen_active() != s_scr) {
        return;
    }
    lv_label_set_text_fmt(s_temp, "%d\xC2\xB0", (int)lroundf(c));
    float f = (c - T_LO) / (T_HI - T_LO);
    f = f < 0 ? 0 : (f > 1 ? 1 : f);
    lv_obj_set_width(s_bar, (int32_t)(4 + f * (BAR_W - 4)));
    float pf = (s_peak - T_LO) / (T_HI - T_LO);
    pf = pf < 0 ? 0 : (pf > 1 ? 1 : pf);
    lv_obj_align(s_peak_mark, LV_ALIGN_CENTER, (int32_t)(-BAR_W / 2 + pf * BAR_W), 46);
    lv_label_set_text_fmt(s_peak_lbl, "%d\xC2\xB0", (int)lroundf(s_peak));

    char b[16];
    ui_fmt_fixed(b, sizeof(b), g_vdata.lambda * 14.7f, 1, false);
    lv_label_set_text(s_afr, b);
    ui_fmt_fixed(b, sizeof(b), g_vdata.lambda, 2, false);
    lv_label_set_text(s_lambda, b);

    /* boja: plavo -> narancasto -> crveno, cijeli zaslon blago zasja */
    const int lvl = c >= HOT_C ? 2 : (c >= WARN_C ? 1 : 0);
    if (lvl != s_level) {
        s_level = lvl;
        static const uint32_t COL[3] = { UI_BLUE, 0xFF8A1E, UI_RED };
        static const char *const ST[3] = { IC_FIRE "  NORMAL", IC_FIRE "  HOT", IC_FIRE "  VERY HOT" };
        lv_obj_set_style_bg_color(s_bar, lv_color_hex(COL[lvl]), 0);
        lv_obj_set_style_text_color(s_temp, lv_color_hex(lvl ? COL[lvl] : UI_TEXT), 0);
        lv_label_set_text(ui_chip_label(s_state), ST[lvl]);
        ui_chip_style(s_state, lvl ? UI_TEXT : UI_BLUE_LIGHT, lvl ? COL[lvl] : UI_PANEL, LV_OPA_COVER, COL[lvl]);
        if (lvl == 0) {
            lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_tint, lv_color_hex(lvl == 2 ? 0x9A0010 : 0x8A3A00), 0);
            lv_obj_set_style_bg_opa(s_tint, lvl == 2 ? 80 : 55, 0);
        }
    }
}

static void tap_cb(lv_event_t *e)
{
    (void)e;
    s_peak = g_vdata.cat_c; /* dodir: nova najtoplija tocka od sada */
}

lv_obj_t *ui_exhaust_create(void)
{
    s_scr = ui_screen();
    s_tint = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_tint);
    lv_obj_set_size(s_tint, 466, 466);
    lv_obj_center(s_tint);
    lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);

    ui_title(s_scr, IC_FIRE, "EXHAUST");
    s_temp = ui_label(s_scr, &font_num_xl, UI_TEXT, "--", 0, UI_VALUE_Y + 4);
    lv_obj_t *u = ui_label(s_scr, &font_txt, UI_SUB, "CATALYST  \xC2\xB0" "C", 0, UI_UNIT_Y + 8);
    lv_obj_set_style_text_letter_space(u, 3, 0);

    /* traka 200-1000 */
    lv_obj_t *track = lv_obj_create(s_scr);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, BAR_W, BAR_H);
    lv_obj_set_style_radius(track, BAR_H / 2, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(UI_BLUE_OFF), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, 46);
    lv_obj_remove_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s_bar = lv_obj_create(track);
    lv_obj_remove_style_all(s_bar);
    lv_obj_set_size(s_bar, 4, BAR_H);
    lv_obj_set_style_radius(s_bar, BAR_H / 2, 0);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, 0);
    s_peak_mark = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_peak_mark);
    lv_obj_set_size(s_peak_mark, 4, BAR_H + 12);
    lv_obj_set_style_bg_color(s_peak_mark, lv_color_hex(UI_TEXT), 0);
    lv_obj_set_style_bg_opa(s_peak_mark, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_peak_mark, LV_OBJ_FLAG_CLICKABLE);
    ui_label(s_scr, &font_txt, UI_DIM, "200", -BAR_W / 2 + 10, 70);
    ui_label(s_scr, &font_txt, UI_DIM, "600", 0, 70);
    ui_label(s_scr, &font_txt, UI_DIM, "1000", BAR_W / 2 - 14, 70);

    s_peak_lbl = ui_stat(s_scr, -100, 104, IC_UP, "PEAK");
    s_afr = ui_stat(s_scr, 0, 104, IC_FUEL, "AFR");
    s_lambda = ui_stat(s_scr, 100, 104, IC_EQ, "LAMBDA");

    s_state = ui_chip(s_scr, 0, 176, 150, 34, &font_txt_b, "");
    lv_obj_add_flag(s_scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_scr, tap_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_timer_create(ex_update, UPDATE_MS, NULL);
    return s_scr;
}
