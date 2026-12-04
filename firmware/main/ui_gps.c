#include "ui.h"
#include "ui_theme.h"
#include "gps.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* GPS: kompas koji se okrece sa smjerom voznje (smjer je uvijek gore),
 * velika GPS brzina, smjer u stupnjevima, sateliti, visina i koordinate. */

#define UPDATE_MS 50
#define N_TICK    36            /* svakih 10 stupnjeva */
#define R_TICK_O  222
#define R_LBL     182

static lv_obj_t *s_scr;
static lv_obj_t *s_tick[N_TICK];
static lv_point_precise_t s_tick_pts[N_TICK][2];
static lv_obj_t *s_card[8];
static lv_obj_t *s_speed, *s_head, *s_sats, *s_alt, *s_coord, *s_state;
static float s_shown = -999.0f;     /* zadnji iscrtani smjer */
static float s_course;              /* zagladjeni smjer */

static const char *const CARD[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };

static void compass_place(float heading)
{
    /* smjer voznje je gore: oznaka s kutom a stoji na (a - heading) */
    for (int i = 0; i < N_TICK; i++) {
        const float deg = i * 10.0f - heading;
        const bool major = (i % 9) == 0;     /* N E S W */
        const bool mid = (i % 3) == 0;
        const int32_t r_in = major ? 200 : (mid ? 207 : 212);
        ui_tick_place(s_tick[i], s_tick_pts[i], deg, r_in, R_TICK_O, major ? 5 : 3);
    }
    for (int i = 0; i < 8; i++) {
        const float a = (i * 45.0f - heading) * (float)M_PI / 180.0f;
        lv_obj_align(s_card[i], LV_ALIGN_CENTER, (int32_t)lroundf(R_LBL * sinf(a)),
                     (int32_t)lroundf(-R_LBL * cosf(a)));
    }
}

static void gps_update(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr) {
        return;
    }
    const bool fix = g_gps.fix;

    /* smjer: glatko, najkracim putem */
    if (fix) {
        float d = fmodf(g_gps.course - s_course + 540.0f, 360.0f) - 180.0f;
        s_course = fmodf(s_course + d * 0.25f + 360.0f, 360.0f);
    }
    float diff = fabsf(s_course - s_shown);
    if (diff > 180.0f) {
        diff = 360.0f - diff;
    }
    if (diff >= 0.7f) {
        s_shown = s_course;
        compass_place(s_course);
    }

    char b[48];
    lv_snprintf(b, sizeof(b), "%d", fix ? (int)lroundf(g_gps.speed_kmh) : 0);
    if (strcmp(lv_label_get_text(s_speed), b)) {
        lv_label_set_text(s_speed, b);
    }
    const int hd = (int)lroundf(s_course) % 360;
    lv_snprintf(b, sizeof(b), "%s  %d\xC2\xB0", CARD[((hd + 22) % 360) / 45], hd);
    if (strcmp(lv_label_get_text(ui_chip_label(s_head)), b)) {
        lv_label_set_text(ui_chip_label(s_head), b);
    }
    lv_snprintf(b, sizeof(b), "%d", g_gps.sats);
    if (strcmp(lv_label_get_text(s_sats), b)) {
        lv_label_set_text(s_sats, b);
    }
    lv_snprintf(b, sizeof(b), fix ? "%d" : "--", (int)lroundf(g_gps.alt_m));
    if (strcmp(lv_label_get_text(s_alt), b)) {
        lv_label_set_text(s_alt, b);
    }

    if (fix) {
        char la[16], lo[16];
        ui_fmt_fixed(la, sizeof(la), (float)fabs(g_gps.lat), 4, false);
        ui_fmt_fixed(lo, sizeof(lo), (float)fabs(g_gps.lon), 4, false);
        lv_snprintf(b, sizeof(b), "%s %s   %s %s", la, g_gps.lat >= 0 ? "N" : "S", lo, g_gps.lon >= 0 ? "E" : "W");
    } else if (!g_gps.present) {
        lv_snprintf(b, sizeof(b), "%s", g_gps_diag);   /* zasto nema modula */
    } else {
        lv_snprintf(b, sizeof(b), "%s", g_gps_diag);
    }
    if (strcmp(lv_label_get_text(s_coord), b)) {
        lv_label_set_text(s_coord, b);
    }

    /* stanje: nema modula / trazi satelite / ok */
    const int st = !g_gps.present ? 0 : (!fix ? 1 : 2);
    static int s_st = -1;
    if (st != s_st) {
        s_st = st;
        if (st == 2) {
            lv_obj_add_flag(s_state, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_head, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_state, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_head, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(ui_chip_label(s_state), st == 0 ? IC_GPS "  NO GPS" : IC_GPS "  SEARCHING");
            ui_chip_style(s_state, st == 0 ? UI_RED : 0xFFB020, UI_PANEL, LV_OPA_COVER, st == 0 ? UI_RED : 0xFFB020);
        }
        lv_obj_set_style_text_color(s_speed, lv_color_hex(st == 2 ? UI_TEXT : UI_DIM), 0);
    }
}

lv_obj_t *ui_gps_create(void)
{
    s_scr = ui_screen();

    for (int i = 0; i < N_TICK; i++) {
        const bool major = (i % 9) == 0;
        s_tick[i] = ui_tick(s_scr, s_tick_pts[i], i * 10.0f, 207, R_TICK_O, major ? 5 : 3,
                            major ? UI_BLUE : ((i % 3) == 0 ? 0x2A4A8A : 0x1A2C52));
    }
    for (int i = 0; i < 8; i++) {
        const bool main4 = (i % 2) == 0;
        s_card[i] = ui_label(s_scr, &font_txt_b, i == 0 ? UI_RED : UI_TEXT, CARD[i], 0, 0);
        if (!main4) {
            lv_obj_add_flag(s_card[i], LV_OBJ_FLAG_HIDDEN); /* samo N E S W: vise mjesta za podatke */
        }
    }
    /* fiksna oznaka smjera voznje na vrhu */
    static lv_point_precise_t mark[3] = { { 0, 0 }, { 12, 16 }, { 24, 0 } };
    lv_obj_t *m = lv_line_create(s_scr);
    lv_line_set_points(m, mark, 3);
    lv_obj_set_style_line_width(m, 5, 0);
    lv_obj_set_style_line_rounded(m, true, 0);
    lv_obj_set_style_line_color(m, lv_color_hex(UI_RED), 0);
    lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 6);

    ui_title(s_scr, IC_SAT, "GPS");

    s_speed = ui_label(s_scr, &font_num_xl, UI_TEXT, "0", 0, UI_VALUE_Y + 6);
    lv_obj_t *u = ui_label(s_scr, &font_txt, UI_SUB, "KM/H  GPS", 0, UI_UNIT_Y + 6);
    lv_obj_set_style_text_letter_space(u, 3, 0);

    s_head = ui_chip(s_scr, 0, 48, 150, 38, &font_txt_b, "N  0\xC2\xB0");
    ui_chip_style(s_head, UI_TEXT, UI_PANEL, LV_OPA_COVER, UI_BLUE);
    s_state = ui_chip(s_scr, 0, 48, 170, 38, &font_txt_b, "");
    lv_obj_add_flag(s_state, LV_OBJ_FLAG_HIDDEN);

    s_sats = ui_stat(s_scr, -66, 98, IC_SAT, "SATS");
    s_alt = ui_stat(s_scr, 66, 98, IC_PLACE, "ALT M");

    s_coord = ui_label(s_scr, &font_txt, UI_SUB, "", 0, 148);
    lv_obj_set_style_text_letter_space(s_coord, 1, 0);

    compass_place(0);
    s_shown = 0;
    lv_timer_create(gps_update, UPDATE_MS, NULL);
    return s_scr;
}
