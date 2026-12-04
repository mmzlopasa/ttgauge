#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>

/* KNOCK: pretpaljenje veliko, 6 stupaca (V6) s povucenim paljenjem po cilindru.
 * Plava crtica na vrhu = cilindar cist, crveno punjenje prema dolje = povuceno. */

#define UPDATE_MS   100
#define BAR_W       30
#define BAR_H       104
#define BAR_GAP     14
#define RETARD_MAX  6.0f
#define BARS_Y      44

static lv_obj_t *s_ign;
static lv_obj_t *s_fill[VDATA_CYL];
static lv_obj_t *s_cap[VDATA_CYL];
static lv_obj_t *s_val[VDATA_CYL];
static int8_t s_state[VDATA_CYL];
static lv_obj_t *s_worst;
static float s_worst_v;
static int s_worst_cyl;
static uint32_t s_worst_t;

#define HOLD_MS 15000
#define COL_OK   UI_BLUE
#define COL_MILD 0xFFA020
#define COL_BAD  UI_RED

/* 0 = cisto, 1 = blago (do 1.5 stupnja), 2 = jako */
static int8_t sev(float k)
{
    return k > -0.05f ? 0 : (k > -1.55f ? 1 : 2);
}

static void cyl_update(lv_timer_t *t)
{
    (void)t;
    const vdata_t *v = &g_vdata;
    char b[16];
    ui_fmt_fixed(b, sizeof(b), v->ign_deg, 1, false);
    lv_label_set_text_fmt(s_ign, "%s\xC2\xB0", b);

    for (int i = 0; i < VDATA_CYL; i++) {
        const float k = v->knock_deg[i];
        int h = (int)lroundf(BAR_H * (-k) / RETARD_MAX);
        if (h > BAR_H) {
            h = BAR_H;
        }
        const int8_t st = h > 0 ? sev(k) : 0;
        lv_obj_set_height(s_fill[i], h > 0 ? h : 1);
        if (st != s_state[i]) {
            s_state[i] = st;
            if (st) {
                lv_obj_remove_flag(s_fill[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(s_fill[i], LV_OBJ_FLAG_HIDDEN);
            }
            const uint32_t col = st == 2 ? COL_BAD : (st == 1 ? COL_MILD : COL_OK);
            lv_obj_set_style_bg_color(s_cap[i], lv_color_hex(col), 0);
            lv_obj_set_style_bg_color(s_fill[i], lv_color_hex(col), 0);
            lv_obj_set_style_text_color(s_val[i], lv_color_hex(st ? col : UI_TEXT), 0);
        }
        if (k < -0.05f && k <= s_worst_v) {   /* najgore povlacenje drzi se 15 s */
            s_worst_v = k;
            s_worst_cyl = i + 1;
            s_worst_t = lv_tick_get();
        }
        if (st) {
            ui_fmt_fixed(b, sizeof(b), k, 1, false);
            lv_label_set_text(s_val[i], b);
        } else {
            lv_label_set_text(s_val[i], "0");
        }
    }
    if (s_worst_cyl && lv_tick_elaps(s_worst_t) > HOLD_MS) {
        s_worst_cyl = 0;
        s_worst_v = 0;
    }
    if (s_worst_cyl) {
        ui_fmt_fixed(b, sizeof(b), s_worst_v, 1, false);
        lv_label_set_text_fmt(s_worst, "WORST  CYL %d  %s\xC2\xB0", s_worst_cyl, b);
        lv_obj_set_style_text_color(s_worst, lv_color_hex(sev(s_worst_v) == 2 ? COL_BAD : COL_MILD), 0);
    } else {
        lv_label_set_text(s_worst, "ALL CYLINDERS CLEAN");
        lv_obj_set_style_text_color(s_worst, lv_color_hex(UI_SUB), 0);
    }
}

lv_obj_t *ui_cyl_create(void)
{
    lv_obj_t *scr = ui_screen();
    ui_title(scr, IC_FIRE, "KNOCK");

    s_ign = ui_label(scr, &font_num_l, UI_TEXT, "0.0", 0, -80);
    lv_obj_t *u = ui_label(scr, &font_txt, UI_SUB, "IGNITION  BTDC", 0, -38);
    lv_obj_set_style_text_letter_space(u, 2, 0);

    const int total = VDATA_CYL * BAR_W + (VDATA_CYL - 1) * BAR_GAP;
    for (int i = 0; i < VDATA_CYL; i++) {
        const int x = -total / 2 + BAR_W / 2 + i * (BAR_W + BAR_GAP);

        lv_obj_t *track = lv_obj_create(scr);
        lv_obj_remove_style_all(track);
        lv_obj_set_size(track, BAR_W, BAR_H);
        lv_obj_set_style_radius(track, 8, 0);
        lv_obj_set_style_bg_color(track, lv_color_hex(UI_PANEL), 0);
        lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(track, lv_color_hex(UI_PANEL_EDGE), 0);
        lv_obj_set_style_border_width(track, 1, 0);
        lv_obj_set_style_clip_corner(track, true, 0);
        lv_obj_remove_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_align(track, LV_ALIGN_CENTER, x, BARS_Y);

        s_fill[i] = lv_obj_create(track);
        lv_obj_remove_style_all(s_fill[i]);
        lv_obj_set_size(s_fill[i], BAR_W, 1);
        lv_obj_set_style_bg_color(s_fill[i], lv_color_hex(UI_RED), 0);
        lv_obj_set_style_bg_grad_color(s_fill[i], lv_color_hex(UI_RED_OFF), 0);
        lv_obj_set_style_bg_grad_dir(s_fill[i], LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_opa(s_fill[i], LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_fill[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(s_fill[i], LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_add_flag(s_fill[i], LV_OBJ_FLAG_HIDDEN);

        s_cap[i] = lv_obj_create(scr);
        lv_obj_remove_style_all(s_cap[i]);
        lv_obj_set_size(s_cap[i], BAR_W - 6, 5);
        lv_obj_set_style_radius(s_cap[i], 2, 0);
        lv_obj_set_style_bg_color(s_cap[i], lv_color_hex(UI_BLUE), 0);
        lv_obj_set_style_bg_opa(s_cap[i], LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_cap[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(s_cap[i], LV_ALIGN_CENTER, x, BARS_Y - BAR_H / 2 - 7);

        lv_obj_t *n = ui_label(scr, &font_txt, UI_SUB, "", x, BARS_Y + BAR_H / 2 + 16);
        lv_label_set_text_fmt(n, "%d", i + 1);
        s_val[i] = ui_label(scr, &font_txt_b, UI_TEXT, "0", x, BARS_Y + BAR_H / 2 + 38);
        s_state[i] = 0;
    }

    s_worst = ui_label(scr, &font_txt_b, UI_SUB, "", 0, BARS_Y + BAR_H / 2 + 66);
    lv_obj_t *f = s_worst;
    lv_obj_set_style_text_letter_space(f, 2, 0);

    cyl_update(NULL);
    lv_timer_create(cyl_update, UPDATE_MS, NULL);
    return scr;
}
