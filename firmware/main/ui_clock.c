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

/* Brojcanik */
#define TICK_R_OUT        226
#define TICK_MINOR_LEN    10
#define TICK_MINOR_W      2
#define TICK_MAJOR_LEN    24
#define TICK_MAJOR_W      5
#define NUMERAL_R         180

/* Kazaljke: duljina prema vrhu, rep iza sredine, debljina */
#define HOUR_LEN   120
#define HOUR_TAIL  20
#define HOUR_W     10
#define MIN_LEN    175
#define MIN_TAIL   22
#define MIN_W      7
#define SEC_LEN    200
#define SEC_TAIL   45
#define SEC_W      3

#define COLOR_TICK_MINOR  0x8A8A8A
#define COLOR_WHITE       0xF2F2F2
#define COLOR_ACCENT      0xFF3B1F   /* sekundna kazaljka i srediste */
#define COLOR_DATE        0x6FA8FF

#define UPDATE_MS  33   /* oko 30 osvjezavanja u sekundi za glatku sekundnu kazaljku */

typedef struct {
    lv_obj_t *obj;
    lv_point_precise_t pts[2];
    int32_t len, tail, width;
    float last_deg;
} hand_t;

static hand_t s_hour, s_min, s_sec;
static lv_point_precise_t s_tick_pts[60][2];
static lv_obj_t *s_date;
static int s_last_mday = -1;

/* Postavlja liniju od repa do vrha pod kutem deg (0 = gore, smjer kazaljke na satu).
 * Objekt se pozicionira tocno oko linije da LVGL osvjezava samo mali dio zaslona. */
static void line_place(lv_obj_t *obj, lv_point_precise_t pts[2], float deg,
                       int32_t r_from, int32_t r_to, int32_t width)
{
    const float s = sinf(deg * DEG2RAD);
    const float c = cosf(deg * DEG2RAD);
    const int32_t x1 = CX + (int32_t)lroundf(r_from * s);
    const int32_t y1 = CY - (int32_t)lroundf(r_from * c);
    const int32_t x2 = CX + (int32_t)lroundf(r_to * s);
    const int32_t y2 = CY - (int32_t)lroundf(r_to * c);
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
                      int32_t width, uint32_t color)
{
    h->obj = line_create(parent, width, color);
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
    line_place(h->obj, h->pts, deg, -h->tail, h->len, h->width);
}

static lv_obj_t *dot_create(lv_obj_t *parent, int32_t d, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(o, LV_ALIGN_CENTER, 0, 0);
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

    if (lt.tm_mday != s_last_mday) {
        s_last_mday = lt.tm_mday;
        lv_label_set_text_fmt(s_date, "%02d.%02d.", lt.tm_mday, lt.tm_mon + 1);
    }
}

lv_obj_t *ui_clock_create(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* Minutne i satne oznake */
    for (int i = 0; i < 60; i++) {
        const bool major = (i % 5) == 0;
        const int32_t len = major ? TICK_MAJOR_LEN : TICK_MINOR_LEN;
        const int32_t w = major ? TICK_MAJOR_W : TICK_MINOR_W;
        lv_obj_t *tk = line_create(scr, w, major ? COLOR_WHITE : COLOR_TICK_MINOR);
        lv_obj_set_style_line_rounded(tk, false, 0);
        line_place(tk, s_tick_pts[i], i * 6.0f, TICK_R_OUT - len, TICK_R_OUT, w);
    }

    /* Brojevi 1-12 */
    static const char *const numerals[12] = {
        "12", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"
    };
    for (int i = 0; i < 12; i++) {
        const float a = i * 30.0f * DEG2RAD;
        lv_obj_t *lbl = lv_label_create(scr);
        lv_label_set_text_static(lbl, numerals[i]);
        lv_obj_set_style_text_font(lbl, &font_num_m, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(COLOR_WHITE), 0);
        lv_obj_align(lbl, LV_ALIGN_CENTER,
                     (int32_t)lroundf(NUMERAL_R * sinf(a)),
                     (int32_t)lroundf(-NUMERAL_R * cosf(a)));
    }

    /* Datum ispod sredista */
    s_date = lv_label_create(scr);
    lv_obj_set_style_text_font(s_date, &font_txt_b, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(COLOR_DATE), 0);
    lv_label_set_text(s_date, "");
    lv_obj_align(s_date, LV_ALIGN_CENTER, 0, 85);

    /* Kazaljke: sat, minuta, sekunda (sekunda je zadnja pa je iznad ostalih) */
    hand_init(&s_hour, scr, HOUR_LEN, HOUR_TAIL, HOUR_W, COLOR_WHITE);
    hand_init(&s_min, scr, MIN_LEN, MIN_TAIL, MIN_W, COLOR_WHITE);
    hand_init(&s_sec, scr, SEC_LEN, SEC_TAIL, SEC_W, COLOR_ACCENT);

    /* Srediste */
    dot_create(scr, 22, COLOR_ACCENT);
    dot_create(scr, 8, 0x000000);

    s_last_mday = -1;
    clock_update(NULL);
    lv_timer_create(clock_update, UPDATE_MS, NULL);
    return scr;
}
