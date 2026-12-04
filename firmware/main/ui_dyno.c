#include "ui.h"
#include "ui_theme.h"
#include "pulls.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* DYNO: krivulja snage (KS) i momenta (Nm) iz poteza punim gasom u jednoj brzini.
 * Dok potez traje crta se uzivo; inace najbolji ili zadnji (dodir mijenja). */

#define UPDATE_MS 100
#define CH_W   300
#define CH_H   118
#define CH_Y   44           /* sredina grafa od sredine zaslona */
#define KS_MAX 300.0f
#define NM_MAX 400.0f
#define RPM_LO 1000
#define RPM_HI 7000

static lv_obj_t *s_scr;
static lv_obj_t *s_ks, *s_ks_at, *s_nm, *s_nm_at, *s_view;
static lv_obj_t *s_line_ks, *s_line_nm;
static lv_point_precise_t s_pts_ks[PULL_BINS], s_pts_nm[PULL_BINS];
static bool s_show_last;
static uint32_t s_seen = (uint32_t)-1;
static int s_mode = -1;

static void tick_label(const char *t, int32_t x, int32_t y)
{
    lv_obj_t *l = ui_label(s_scr, &font_txt, UI_SUB, t, x, y);
    (void)l;
}

static int curve_points(const pull_curve_t *c, bool ks, lv_point_precise_t *pts)
{
    int n = 0;
    for (int b = RPM_LO / 100; b <= RPM_HI / 100 && b < PULL_BINS; b++) {
        const uint16_t v = ks ? c->ks[b] : c->nm[b];
        if (!v) {
            continue;
        }
        const float fx = (b * 100.0f - RPM_LO) / (RPM_HI - RPM_LO);
        const float fy = v / (ks ? KS_MAX : NM_MAX);
        pts[n].x = fx * CH_W;
        pts[n].y = CH_H - (fy > 1.0f ? 1.0f : fy) * CH_H;
        n++;
    }
    return n;
}

static void show(const pull_curve_t *c, const pull_t *p, int mode)
{
    const int nk = curve_points(c, true, s_pts_ks);
    const int nn = curve_points(c, false, s_pts_nm);
    lv_line_set_points(s_line_ks, s_pts_ks, nk > 1 ? nk : 0);
    lv_line_set_points(s_line_nm, s_pts_nm, nn > 1 ? nn : 0);
    char b[24];
    if (p->pk_ks) {
        lv_label_set_text_fmt(s_ks, "%u", p->pk_ks);
        lv_snprintf(b, sizeof(b), "KS @ %u.%uk", p->pk_ks_rpm / 1000, (p->pk_ks_rpm % 1000) / 100);
        lv_label_set_text(s_ks_at, b);
        lv_label_set_text_fmt(s_nm, "%u", p->pk_nm);
        lv_snprintf(b, sizeof(b), "NM @ %u.%uk", p->pk_nm_rpm / 1000, (p->pk_nm_rpm % 1000) / 100);
        lv_label_set_text(s_nm_at, b);
    } else {
        lv_label_set_text(s_ks, "--");
        lv_label_set_text(s_ks_at, "KS");
        lv_label_set_text(s_nm, "--");
        lv_label_set_text(s_nm_at, "NM");
    }
    if (mode != s_mode) {
        s_mode = mode;
        static const char *const M[3] = { IC_TROPHY "  BEST", IC_CHART "  LAST", IC_BOLT "  LIVE" };
        lv_label_set_text(ui_chip_label(s_view), M[mode]);
        ui_chip_style(s_view, mode == 2 ? UI_TEXT : UI_BLUE_LIGHT, mode == 2 ? UI_RED : UI_PANEL, LV_OPA_COVER,
                      mode == 2 ? UI_RED : UI_BLUE_DEEP);
    }
}

static void dyno_update(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr || g_pulls.changes == s_seen) {
        return;
    }
    s_seen = g_pulls.changes;
    if (g_pulls.active) {
        show(&g_pulls.live, &g_pulls.live_info, 2);
    } else if (s_show_last) {
        show(&g_pulls.last, &g_pulls.last_info, 1);
    } else {
        show(&g_pulls.best, &g_pulls.best_info, 0);
    }
}

static void tap_cb(lv_event_t *e)
{
    (void)e;
    s_show_last = !s_show_last;
    s_seen = (uint32_t)-1;
    dyno_update(NULL);
}

lv_obj_t *ui_dyno_create(void)
{
    s_scr = ui_screen();
    ui_title(s_scr, IC_CHART, "DYNO");

    s_ks = ui_label(s_scr, &font_num_l, UI_ICE, "--", -78, -78);
    s_ks_at = ui_label(s_scr, &font_txt_b, UI_SUB, "KS", -78, -32);
    s_nm = ui_label(s_scr, &font_num_l, UI_RED, "--", 78, -78);
    s_nm_at = ui_label(s_scr, &font_txt_b, UI_SUB, "NM", 78, -32);

    /* graf: okvir, mreza, krivulje */
    lv_obj_t *box = lv_obj_create(s_scr);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, CH_W, CH_H);
    lv_obj_align(box, LV_ALIGN_CENTER, 0, CH_Y);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i <= 6; i++) {
        lv_obj_t *g = lv_obj_create(box);
        lv_obj_remove_style_all(g);
        lv_obj_set_size(g, 1, CH_H);
        lv_obj_set_pos(g, i * CH_W / 6, 0);
        lv_obj_set_style_bg_color(g, lv_color_hex(UI_LINE), 0);
        lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
        char b[4];
        snprintf(b, sizeof(b), "%d", i + 1);
        tick_label(b, -CH_W / 2 + i * CH_W / 6, CH_Y + CH_H / 2 + 14);
    }
    for (int i = 0; i <= 3; i++) {
        lv_obj_t *g = lv_obj_create(box);
        lv_obj_remove_style_all(g);
        lv_obj_set_size(g, CH_W, 1);
        lv_obj_set_pos(g, 0, i * (CH_H - 1) / 3);
        lv_obj_set_style_bg_color(g, lv_color_hex(UI_LINE), 0);
        lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
    }
    s_line_nm = lv_line_create(box);
    lv_obj_set_style_line_width(s_line_nm, 4, 0);
    lv_obj_set_style_line_color(s_line_nm, lv_color_hex(UI_RED), 0);
    lv_obj_set_style_line_rounded(s_line_nm, true, 0);
    s_line_ks = lv_line_create(box);
    lv_obj_set_style_line_width(s_line_ks, 5, 0);
    lv_obj_set_style_line_color(s_line_ks, lv_color_hex(UI_ICE), 0);
    lv_obj_set_style_line_rounded(s_line_ks, true, 0);
    lv_obj_t *x = ui_label(s_scr, &font_txt, UI_DIM, "x1000 RPM", 0, CH_Y + CH_H / 2 + 34);
    lv_obj_set_style_text_letter_space(x, 2, 0);

    s_view = ui_chip(s_scr, 0, 178, 130, 34, &font_txt_b, "");
    lv_obj_add_flag(s_scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_scr, tap_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_timer_create(dyno_update, UPDATE_MS, NULL);
    s_seen = (uint32_t)-1;
    s_mode = -1;
    show(&g_pulls.best, &g_pulls.best_info, 0);
    return s_scr;
}
