#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>

/* INTAKE (atmosferski motor, bez turba): podtlak u usisnoj grani u barima
 * (0.00 = atmosferski tlak, puni gas), luk = apsolutni tlak, najveci podtlak,
 * opterecenje i zaklopka. */

#define MAP_MAX     105.0f
#define UPDATE_MS   50

static ui_ring_t s_ring;
static lv_obj_t *s_val;
static lv_obj_t *s_kpa;
static lv_obj_t *s_min_chip;
static lv_obj_t *s_load;
static lv_obj_t *s_thr;
static float s_min_bar = 0.0f;

static void intake_update(lv_timer_t *t)
{
    (void)t;
    const vdata_t *v = &g_vdata;
    char b[16];
    ui_ring_set(&s_ring, v->map_kpa / MAP_MAX);

    const float bar = (v->map_kpa - v->baro_kpa) / 100.0f;
    ui_fmt_fixed(b, sizeof(b), bar, 2, false);
    lv_label_set_text(s_val, b);
    lv_label_set_text_fmt(s_kpa, "BAR    %d KPA", (int)lroundf(v->map_kpa));

    if (bar < s_min_bar) {
        s_min_bar = bar;
        ui_fmt_fixed(b, sizeof(b), s_min_bar, 2, false);
        lv_label_set_text_fmt(ui_chip_label(s_min_chip), IC_CHART "  MIN %s", b);
    }
    lv_label_set_text_fmt(s_load, "%d%%", (int)lroundf(v->load_pct));
    lv_label_set_text_fmt(s_thr, "%d%%", (int)lroundf(v->throttle_pct));
}

lv_obj_t *ui_intake_create(void)
{
    lv_obj_t *scr = ui_screen();
    ui_ring_std(&s_ring, scr, 2.0f);

    static lv_point_precise_t pts[6][2];
    for (int i = 0; i <= 5; i++) {
        const float kpa = i * 20.0f;
        const float deg = UI_ARC_START + UI_ARC_SPAN * kpa / MAP_MAX;
        ui_tick(scr, pts[i], deg, 182, 192, 3, UI_SUB);
        const float a = deg * 3.14159265f / 180.0f;
        lv_obj_t *l = ui_label(scr, &font_txt, UI_DIM, "", (int32_t)lroundf(168 * sinf(a)),
                               (int32_t)lroundf(-168 * cosf(a)));
        lv_label_set_text_fmt(l, "%d", (int)kpa);
    }

    ui_title(scr, IC_PRESS, "INTAKE");
    s_val = ui_label(scr, &font_num_xl, UI_TEXT, "0.00", 0, UI_VALUE_Y);
    s_kpa = ui_label(scr, &font_txt, UI_SUB, "", 0, UI_UNIT_Y);
    lv_obj_set_style_text_letter_space(s_kpa, 2, 0);

    s_min_chip = ui_chip(scr, 0, 38, 150, 34, &font_txt_b, IC_CHART "  MIN 0.00");
    lv_obj_set_style_text_color(lv_obj_get_child(s_min_chip, 0), lv_color_hex(UI_BLUE_LIGHT), 0);

    s_load = ui_stat(scr, -78, 104, IC_CAR, "LOAD");
    s_thr = ui_stat(scr, 78, 104, IC_TUNE, "THROTTLE");

    intake_update(NULL);
    lv_timer_create(intake_update, UPDATE_MS, NULL);
    return scr;
}
