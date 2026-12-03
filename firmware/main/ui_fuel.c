#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>

/* FUEL: lambda velika, AFR, graf lambde zadnjih ~15 s s ciljnom linijom,
 * kratkorocna i dugorocna korekcija goriva. */

#define UPDATE_MS   100
#define CHART_N     80
#define CHART_EVERY 2      /* tocka na grafu svakih 200 ms */
#define L_MIN       70     /* lambda * 100 */
#define L_MAX       130

static lv_obj_t *s_lambda;
static lv_obj_t *s_afr;
static lv_obj_t *s_chart;
static lv_chart_series_t *s_ser;
static lv_chart_series_t *s_tgt;
static lv_obj_t *s_stft, *s_ltft;
static int s_tick;
static int s_lean = -1;

static int clamp_l(float l)
{
    int v = (int)lroundf(l * 100.0f);
    return v < L_MIN ? L_MIN : (v > L_MAX ? L_MAX : v);
}

static void fuel_update(lv_timer_t *t)
{
    (void)t;
    const vdata_t *v = &g_vdata;
    char b[16];
    ui_fmt_fixed(b, sizeof(b), v->lambda, 2, false);
    lv_label_set_text(s_lambda, b);
    ui_fmt_fixed(b, sizeof(b), v->lambda * 14.7f, 1, false);
    lv_label_set_text_fmt(s_afr, "LAMBDA    AFR %s", b);

    /* Bez goriva (kocenje motorom) lambda ide u siromasno: prikaz sivo */
    const int lean = v->lambda > 1.3f;
    if (lean != s_lean) {
        s_lean = lean;
        lv_obj_set_style_text_color(s_lambda, lv_color_hex(lean ? UI_DIM : UI_TEXT), 0);
    }

    if (++s_tick >= CHART_EVERY) {
        s_tick = 0;
        lv_chart_set_next_value(s_chart, s_ser, clamp_l(v->lambda));
        lv_chart_set_next_value(s_chart, s_tgt, clamp_l(v->lambda_target));
    }

    ui_fmt_fixed(b, sizeof(b), v->stft_pct, 1, true);
    lv_label_set_text_fmt(s_stft, "%s%%", b);
    ui_fmt_fixed(b, sizeof(b), v->ltft_pct, 1, true);
    lv_label_set_text_fmt(s_ltft, "%s%%", b);
}

lv_obj_t *ui_fuel_create(void)
{
    lv_obj_t *scr = ui_screen();
    ui_title(scr, IC_WAVES, "FUEL");

    s_lambda = ui_label(scr, &font_num_xl, UI_TEXT, "1.00", 0, UI_VALUE_Y);
    s_afr = ui_label(scr, &font_txt, UI_SUB, "", 0, UI_UNIT_Y);
    lv_obj_set_style_text_letter_space(s_afr, 2, 0);

    s_chart = lv_chart_create(scr);
    lv_obj_remove_style_all(s_chart);
    lv_obj_set_size(s_chart, 260, 62);
    lv_obj_align(s_chart, LV_ALIGN_CENTER, 0, 52);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, CHART_N);
    lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, L_MIN, L_MAX);
    lv_chart_set_update_mode(s_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(s_chart, 3, 0);
    lv_obj_set_style_line_color(s_chart, lv_color_hex(UI_LINE), LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_width(s_chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(s_chart, 0, LV_PART_INDICATOR);
    lv_obj_remove_flag(s_chart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s_tgt = lv_chart_add_series(s_chart, lv_color_hex(UI_DIM), LV_CHART_AXIS_PRIMARY_Y);
    s_ser = lv_chart_add_series(s_chart, lv_color_hex(UI_BLUE), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(s_chart, s_ser, 100);
    lv_chart_set_all_values(s_chart, s_tgt, 100);

    s_stft = ui_stat(scr, -82, 118, IC_FUEL, "SHORT");
    s_ltft = ui_stat(scr, 82, 118, IC_FUEL, "LONG");

    fuel_update(NULL);
    lv_timer_create(fuel_update, UPDATE_MS, NULL);
    return scr;
}
