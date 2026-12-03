#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>

/* OIL / WATER: lijevi luk ulje, desni luk voda (rastu odozdo prema gore),
 * u sredini dvije velike vrijednosti. Iznad granice vrijednost postaje crvena. */

#define T_MIN        50.0f
#define T_MAX        150.0f
#define OIL_WARN     125.0f
#define WATER_WARN   110.0f
#define UPDATE_MS    200

static ui_ring_t s_oil_ring, s_water_ring;
static lv_obj_t *s_oil_lbl, *s_water_lbl;
static int s_oil_red = -1, s_water_red = -1;

static float frac(float t)
{
    return (t - T_MIN) / (T_MAX - T_MIN);
}

static void scale_side(lv_obj_t *scr, float start, float span)
{
    static lv_point_precise_t pts[2][6][2];
    static int side;
    for (int i = 0; i <= 4; i++) {
        const float deg = start + span * i / 4;
        ui_tick(scr, pts[side][i], deg, 184, 192, 2, UI_DIM);
        const float a = deg * 3.14159265f / 180.0f;
        lv_obj_t *l = ui_label(scr, &font_txt, UI_DIM, "", (int32_t)lroundf(170 * sinf(a)),
                               (int32_t)lroundf(-170 * cosf(a)));
        lv_label_set_text_fmt(l, "%d", (int)(T_MIN + (T_MAX - T_MIN) * i / 4));
    }
    side++;
}

static void value_set(lv_obj_t *lbl, float t, float warn, int *red_state)
{
    lv_label_set_text_fmt(lbl, "%d\xC2\xB0", (int)lroundf(t));
    const int red = t >= warn;
    if (red != *red_state) {
        *red_state = red;
        lv_obj_set_style_text_color(lbl, lv_color_hex(red ? UI_RED : UI_TEXT), 0);
    }
}

static void temps_update(lv_timer_t *t)
{
    (void)t;
    ui_ring_set(&s_oil_ring, frac(g_vdata.oil_c));
    ui_ring_set(&s_water_ring, frac(g_vdata.coolant_c));
    value_set(s_oil_lbl, g_vdata.oil_c, OIL_WARN, &s_oil_red);
    value_set(s_water_lbl, g_vdata.coolant_c, WATER_WARN, &s_water_red);
}

lv_obj_t *ui_temps_create(void)
{
    lv_obj_t *scr = ui_screen();

    /* Ulje: od dolje lijevo (-150) prema gore lijevo (-30); voda zrcalno desno */
    ui_ring_create(&s_oil_ring, scr, 26, -150.0f, 120.0f, UI_SEG_R_IN, UI_SEG_R_OUT, UI_SEG_W,
                   frac(OIL_WARN), true);
    ui_ring_create(&s_water_ring, scr, 26, 150.0f, -120.0f, UI_SEG_R_IN, UI_SEG_R_OUT, UI_SEG_W,
                   frac(WATER_WARN), true);
    scale_side(scr, -150.0f, 120.0f);
    scale_side(scr, 150.0f, -120.0f);

    ui_title(scr, IC_TEMP, "TEMPS");

    lv_obj_t *n = ui_label(scr, &font_txt_b, UI_SUB, IC_OIL "  OIL", 0, -92);
    lv_obj_set_style_text_letter_space(n, 2, 0);
    s_oil_lbl = ui_label(scr, &font_num_xl, UI_TEXT, "--", 0, -34);

    ui_hline(scr, 0, 28, 150, UI_PANEL_EDGE);

    s_water_lbl = ui_label(scr, &font_num_l, UI_TEXT, "--", 0, 74);
    n = ui_label(scr, &font_txt_b, UI_SUB, IC_WATER "  WATER", 0, 120);
    lv_obj_set_style_text_letter_space(n, 2, 0);

    temps_update(NULL);
    lv_timer_create(temps_update, UPDATE_MS, NULL);
    return scr;
}
