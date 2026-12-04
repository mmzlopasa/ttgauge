#include "ui.h"
#include "ui_fonts.h"

#include <math.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

/* Zaslon 466x466, sredina 233,233. */
#define CX 233
#define CY 233

#define DEG2RAD (3.14159265f / 180.0f)

/* Kronograf: skala 5-60 po rubu, digitalno vrijeme gore,
 * mali analogni sat dolje, velika kazaljka mjeri sekunde. */
#define TICK_R_OUT  224
#define NUMERAL_R   178
#define SUB_DY      90           /* mali sat: pomak sredista prema dolje */
#define SUB_R       62

#define SEC_LEN    208
#define SEC_TAIL   34
#define SEC_W      4
#define SUBH_LEN   30
#define SUBH_W     6
#define SUBM_LEN   47
#define SUBM_W     4

#define COLOR_TICK_MINOR  0x6C7486
#define COLOR_TICK_FINE   0x353C4C
#define COLOR_WHITE       0xF2F4F8
#define COLOR_NUM         0xD6DBE4
#define COLOR_ACCENT      0xFF2D2D
#define COLOR_DATE        0x6FA8FF

#define UPDATE_MS  33   /* glatka sekundna kazaljka */

typedef struct {
    lv_obj_t *obj;
    lv_point_precise_t pts[2];
    int32_t len, tail, width, cy;
    float last_deg;
} hand_t;

static hand_t s_hour, s_min, s_sec;
static lv_point_precise_t s_tick_pts[120][2];
static lv_point_precise_t s_sub_pts[12][2];
static lv_obj_t *s_date;
static lv_obj_t *s_digital;
static int s_last_mday = -1;
static int s_last_min = -1;

/* Postavlja liniju od repa do vrha pod kutem deg (0 = gore, smjer kazaljke na satu).
 * Objekt se pozicionira tocno oko linije da LVGL osvjezava samo mali dio zaslona. */
static void line_place_c(lv_obj_t *obj, lv_point_precise_t pts[2], float deg,
                         int32_t r_from, int32_t r_to, int32_t width, int32_t cy)
{
    const float s = sinf(deg * DEG2RAD);
    const float c = cosf(deg * DEG2RAD);
    const int32_t x1 = CX + (int32_t)lroundf(r_from * s);
    const int32_t y1 = cy - (int32_t)lroundf(r_from * c);
    const int32_t x2 = CX + (int32_t)lroundf(r_to * s);
    const int32_t y2 = cy - (int32_t)lroundf(r_to * c);
    const int32_t pad = width / 2 + 2;
    const int32_t minx = (x1 < x2 ? x1 : x2) - pad;
    const int32_t miny = (y1 < y2 ? y1 : y2) - pad;
    const int32_t maxx = (x1 > x2 ? x1 : x2) + pad;
    const int32_t maxy = (y1 > y2 ? y1 : y2) + pad;

    pts[0].x = x1 - minx;
    pts[0].y = y1 - miny;
    pts[1].x = x2 - minx;
    pts[1].y = y2 - miny;
    lv_line_set_points(obj, pts, 2);
    lv_obj_set_pos(obj, minx, miny);
    lv_obj_set_size(obj, maxx - minx + 1, maxy - miny + 1);
}

static void line_place(lv_obj_t *obj, lv_point_precise_t pts[2], float deg,
                       int32_t r_from, int32_t r_to, int32_t width)
{
    line_place_c(obj, pts, deg, r_from, r_to, width, CY);
}

static lv_obj_t *line_create(lv_obj_t *parent, int32_t width, uint32_t color)
{
    lv_obj_t *l = lv_line_create(parent);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return l;
}

static void hand_init(hand_t *h, lv_obj_t *parent, int32_t len, int32_t tail,
                      int32_t width, uint32_t color, int32_t cy)
{
    h->obj = line_create(parent, width, color);
    h->cy = cy;
    h->len = len;
    h->tail = tail;
    h->width = width;
    h->last_deg = -1000.0f;
}

static void hand_set(hand_t *h, float deg, float min_step)
{
    if (fabsf(deg - h->last_deg) < min_step) {
        return;
    }
    h->last_deg = deg;
    line_place_c(h->obj, h->pts, deg, -h->tail, h->len, h->width, h->cy);
}

static lv_obj_t *dot_create_at(lv_obj_t *parent, int32_t d, uint32_t color, int32_t dy);

static lv_obj_t *dot_create(lv_obj_t *parent, int32_t d, uint32_t color)
{
    return dot_create_at(parent, d, color, 0);
}

static lv_obj_t *dot_create_at(lv_obj_t *parent, int32_t d, uint32_t color, int32_t dy)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(o, LV_ALIGN_CENTER, 0, dy);
    return o;
}

static void clock_update(lv_timer_t *t)
{
    (void)t;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm lt;
    localtime_r(&tv.tv_sec, &lt);

    const float sec = lt.tm_sec + tv.tv_usec / 1000000.0f;
    const float min = lt.tm_min + sec / 60.0f;
    const float hour = (lt.tm_hour % 12) + min / 60.0f;

    hand_set(&s_sec, sec * 6.0f, 0.05f);
    hand_set(&s_min, min * 6.0f, 0.2f);
    hand_set(&s_hour, hour * 30.0f, 0.2f);

    if (lt.tm_min != s_last_min) {
        s_last_min = lt.tm_min;
        lv_label_set_text_fmt(s_digital, "%02d:%02d", lt.tm_hour, lt.tm_min);
    }
    if (lt.tm_mday != s_last_mday) {
        static const char *const DAN[7] = { "NED", "PON", "UTO", "SRI", "CET", "PET", "SUB" };
        s_last_mday = lt.tm_mday;
        lv_label_set_text_fmt(s_date, "%s  %02d.%02d.", DAN[lt.tm_wday % 7], lt.tm_mday, lt.tm_mon + 1);
    }
}

lv_obj_t *ui_clock_create(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* Fina skala: 120 crtica (pola sekunde), duze svaku sekundu, najduze svakih 5 */
    for (int i = 0; i < 120; i++) {
        const bool major = (i % 10) == 0;
        const bool sec = (i % 2) == 0;
        const int32_t len = major ? 22 : (sec ? 12 : 7);
        const int32_t w = major ? 4 : (sec ? 2 : 1);
        lv_obj_t *tk = line_create(scr, w, major ? COLOR_WHITE : (sec ? COLOR_TICK_MINOR : COLOR_TICK_FINE));
        lv_obj_set_style_line_rounded(tk, false, 0);
        line_place(tk, s_tick_pts[i], i * 3.0f, TICK_R_OUT - len, TICK_R_OUT, w);
    }

    /* Brojevi 5-60 */
    static const char *const numerals[12] = {
        "60", "5", "10", "15", "20", "25", "30", "35", "40", "45", "50", "55"
    };
    for (int i = 0; i < 12; i++) {
        const float a = i * 30.0f * DEG2RAD;
        lv_obj_t *lbl = lv_label_create(scr);
        lv_label_set_text_static(lbl, numerals[i]);
        lv_obj_set_style_text_font(lbl, &font_num_m, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_NUM), 0);
        lv_obj_align(lbl, LV_ALIGN_CENTER, (int32_t)lroundf(NUMERAL_R * sinf(a)),
                     (int32_t)lroundf(-NUMERAL_R * cosf(a)));
    }

    /* Digitalno vrijeme u tamnom okviru */
    lv_obj_t *panel = lv_obj_create(scr);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, 168, 76);
    lv_obj_set_style_radius(panel, 14, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x060A12), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x1E2C48), 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(panel, LV_ALIGN_CENTER, 0, -84);
    s_digital = lv_label_create(panel);
    lv_obj_set_style_text_font(s_digital, &font_num_l, 0);
    lv_obj_set_style_text_color(s_digital, lv_color_hex(COLOR_WHITE), 0);
    lv_label_set_text(s_digital, "00:00");
    lv_obj_center(s_digital);

    /* Dan i datum */
    s_date = lv_label_create(scr);
    lv_obj_set_style_text_font(s_date, &font_txt_b, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(COLOR_DATE), 0);
    lv_obj_set_style_text_letter_space(s_date, 2, 0);
    lv_label_set_text(s_date, "");
    lv_obj_align(s_date, LV_ALIGN_CENTER, 0, -28);

    /* Mali analogni sat dolje */
    lv_obj_t *sub = lv_obj_create(scr);
    lv_obj_remove_style_all(sub);
    lv_obj_set_size(sub, 2 * SUB_R, 2 * SUB_R);
    lv_obj_set_style_radius(sub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sub, lv_color_hex(0x060A12), 0);
    lv_obj_set_style_bg_opa(sub, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sub, 2, 0);
    lv_obj_set_style_border_color(sub, lv_color_hex(0x2A3550), 0);
    lv_obj_remove_flag(sub, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(sub, LV_ALIGN_CENTER, 0, SUB_DY);
    for (int i = 0; i < 12; i++) {
        const bool q = (i % 3) == 0;
        lv_obj_t *tk = line_create(scr, q ? 3 : 2, q ? COLOR_WHITE : COLOR_TICK_MINOR);
        lv_obj_set_style_line_rounded(tk, false, 0);
        line_place_c(tk, s_sub_pts[i], i * 30.0f, SUB_R - (q ? 12 : 8), SUB_R - 3, q ? 3 : 2, CY + SUB_DY);
    }
    static const char *const subn[4] = { "12", "3", "6", "9" };
    for (int i = 0; i < 4; i++) {
        const float a = i * 90.0f * DEG2RAD;
        lv_obj_t *l = lv_label_create(scr);
        lv_label_set_text_static(l, subn[i]);
        lv_obj_set_style_text_font(l, &font_txt, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(COLOR_NUM), 0);
        lv_obj_align(l, LV_ALIGN_CENTER, (int32_t)lroundf(38 * sinf(a)), SUB_DY + (int32_t)lroundf(-38 * cosf(a)));
    }
    hand_init(&s_hour, scr, SUBH_LEN, 6, SUBH_W, COLOR_WHITE, CY + SUB_DY);
    hand_init(&s_min, scr, SUBM_LEN, 8, SUBM_W, COLOR_WHITE, CY + SUB_DY);
    dot_create_at(scr, 12, COLOR_WHITE, SUB_DY);

    /* Velika sekundna kazaljka preko svega */
    hand_init(&s_sec, scr, SEC_LEN, SEC_TAIL, SEC_W, COLOR_WHITE, CY);
    dot_create(scr, 20, COLOR_ACCENT);
    dot_create(scr, 8, 0x000000);

    s_last_mday = -1;
    s_last_min = -1;
    clock_update(NULL);
    lv_timer_create(clock_update, UPDATE_MS, NULL);
    return scr;
}
