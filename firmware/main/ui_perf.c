#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "nvs.h"

/* 0-100 / 100-200 km/h: automatski start i stop, najbolja vremena u NVS-u.
 * Dodir ekrana mijenja prikaz izmedu 0-100 i 100-200 (mjere se oba uvijek). */

#define UPDATE_MS     20
#define SPEED_MAX     200.0f

#define NVS_NS        "perf"
#define NVS_KEY_A     "best_0_100"
#define NVS_KEY_B     "best_100_200"

typedef enum { RUN_ARMED, RUN_RUNNING, RUN_DONE } run_state_t;

typedef struct {
    float from, to;          /* km/h */
    float abort_below;       /* prekid ako brzina padne ispod */
    run_state_t state;
    uint32_t t_start;
    uint32_t last_ms;        /* zadnje mjereno vrijeme */
    uint32_t best_ms;        /* 0 = nema */
    const char *nvs_key;
    bool new_best;
} run_t;

typedef enum { ST_NONE, ST_READY, ST_GO, ST_BEST } status_t;

static run_t s_a = { .from = 0.0f,   .to = 100.0f, .abort_below = -1.0f, .nvs_key = NVS_KEY_A };
static run_t s_b = { .from = 100.0f, .to = 200.0f, .abort_below = 95.0f, .nvs_key = NVS_KEY_B };

static ui_ring_t s_ring;
static lv_obj_t *s_title;
static lv_obj_t *s_time;
static lv_obj_t *s_status;
static lv_obj_t *s_best;
static lv_obj_t *s_speed;
static float s_prev_speed;
static int s_mode;          /* 0 = 0-100, 1 = 100-200 */
static status_t s_status_last = (status_t)-1;
static int s_time_red = -1;

static uint32_t best_load(const char *key)
{
    nvs_handle_t h;
    uint32_t v = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u32(h, key, &v);
        nvs_close(h);
    }
    return v;
}

static void best_save(const char *key, uint32_t ms)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, key, ms);
        nvs_commit(h);
        nvs_close(h);
    }
}

/* Vraca true kad je mjerenje upravo zavrseno. */
static bool run_step(run_t *r, float prev, float speed, uint32_t now)
{
    switch (r->state) {
    case RUN_ARMED:
    case RUN_DONE:
        /* 0-100 krece cim se auto pomakne iz mirovanja; 100-200 kad prijede 100 */
        if ((r->from < 1.0f && prev < 1.0f && speed >= 1.0f) ||
            (r->from >= 1.0f && prev < r->from && speed >= r->from)) {
            r->state = RUN_RUNNING;
            r->t_start = now;
            r->new_best = false;
            r->last_ms = 0;
        }
        break;

    case RUN_RUNNING:
        r->last_ms = now - r->t_start;
        if (speed >= r->to) {
            r->state = RUN_DONE;
            if (r->best_ms == 0 || r->last_ms < r->best_ms) {
                r->best_ms = r->last_ms;
                r->new_best = true;
                best_save(r->nvs_key, r->best_ms);
            }
            return true;
        }
        if ((r->from < 1.0f && speed < 0.5f) || (r->abort_below > 0.0f && speed < r->abort_below)) {
            r->state = RUN_ARMED;
            r->last_ms = 0;
        }
        break;
    }
    return false;
}

static lv_obj_t *s_tint;        /* zeleni sjaj cijelog zaslona kod novog rekorda */
static uint32_t s_best_t0;
static int s_tint_on = -1;

static void fmt_ms(char *buf, size_t n, uint32_t ms)
{
    lv_snprintf(buf, n, "%u.%02u", (unsigned)(ms / 1000), (unsigned)((ms % 1000) / 10));
}

static void status_set(status_t st)
{
    if (st == s_status_last) {
        return;
    }
    s_status_last = st;
    lv_obj_t *l = ui_chip_label(s_status);
    switch (st) {
    case ST_READY:
        lv_label_set_text(l, IC_FLAG "  READY");
        ui_chip_style(s_status, UI_BLUE_LIGHT, UI_PANEL, LV_OPA_COVER, UI_BLUE_DEEP);
        break;
    case ST_GO:
        lv_label_set_text(l, IC_BOLT "  GO GO GO");
        ui_chip_style(s_status, 0x1A1200, 0xFFC83D, LV_OPA_COVER, 0xFFC83D);
        break;
    case ST_BEST:
        lv_label_set_text(l, IC_TROPHY "  NEW BEST");
        ui_chip_style(s_status, 0x06210B, 0x3CFF6E, LV_OPA_COVER, 0x3CFF6E);
        s_best_t0 = lv_tick_get();
        break;
    default:
        lv_label_set_text(l, IC_TIMER "  ARMED");
        ui_chip_style(s_status, UI_SUB, UI_PANEL, LV_OPA_COVER, UI_PANEL_EDGE);
        break;
    }
}

static void view_refresh(void)
{
    const run_t *r = s_mode ? &s_b : &s_a;
    char b[16];
    lv_label_set_text(s_title, s_mode ? IC_FLAG "  100-200 KM/H" : IC_FLAG "  0-100 KM/H");
    if (r->best_ms) {
        fmt_ms(b, sizeof(b), r->best_ms);
        lv_label_set_text(s_best, b);
    } else {
        lv_label_set_text(s_best, "--");
    }
}

static void perf_update(lv_timer_t *t)
{
    (void)t;
    const uint32_t now = lv_tick_get();
    const float speed = g_vdata.speed_kmh;

    const bool done_a = run_step(&s_a, s_prev_speed, speed, now);
    const bool done_b = run_step(&s_b, s_prev_speed, speed, now);
    s_prev_speed = speed;
    if (done_a || done_b) {
        view_refresh();
    }

    ui_ring_set(&s_ring, speed / SPEED_MAX);
    lv_label_set_text_fmt(s_speed, "%d", (int)lroundf(speed));

    const run_t *r = s_mode ? &s_b : &s_a;
    char b[16];
    fmt_ms(b, sizeof(b), r->last_ms);
    lv_label_set_text(s_time, b);
    const int red = r->state == RUN_DONE && r->new_best;
    if (red != s_time_red) {
        s_time_red = red;
        lv_obj_set_style_text_color(s_time, lv_color_hex(red ? 0x3CFF6E : UI_TEXT), 0);
    }

    /* novi rekord: zaslon tri puta zasja zeleno, pa ostaje blagi sjaj 4 s */
    {
        const uint32_t dt = s_best_t0 ? now - s_best_t0 : 99999;
        int on = 0;
        if (dt < 900) {
            on = ((dt / 150) % 2) ? 0 : 2;
        } else if (dt < 5000) {
            on = 1;
        }
        if (on != s_tint_on) {
            s_tint_on = on;
            if (on) {
                lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_bg_opa(s_tint, on == 2 ? 140 : 50, 0);
            } else {
                lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if (r->state == RUN_RUNNING) {
        status_set(ST_GO);
    } else if (r->state == RUN_DONE && r->new_best) {
        status_set(ST_BEST);
    } else if (speed < 1.0f) {
        status_set(ST_READY);
    } else {
        status_set(ST_NONE);
    }
}

void ui_perf_bests(uint32_t *a_ms, uint32_t *b_ms)
{
    *a_ms = s_a.best_ms;
    *b_ms = s_b.best_ms;
}

void ui_perf_reset_best(void)
{
    s_a.best_ms = 0;
    s_b.best_ms = 0;
    s_a.new_best = s_b.new_best = false;
    best_save(NVS_KEY_A, 0);
    best_save(NVS_KEY_B, 0);
    s_time_red = -1;
    s_status_last = (status_t)-1;
    view_refresh();
}

static void tap_cb(lv_event_t *e)
{
    (void)e;
    /* povlacenje prstom nije dodir */
    lv_indev_t *in = lv_indev_active();
    if (in && lv_indev_get_gesture_dir(in) != LV_DIR_NONE) {
        return;
    }
    s_mode = !s_mode;
    s_time_red = -1;
    s_status_last = (status_t)-1;
    view_refresh();
    perf_update(NULL);
}

lv_obj_t *ui_perf_create(void)
{
    s_a.best_ms = best_load(NVS_KEY_A);
    s_b.best_ms = best_load(NVS_KEY_B);

    lv_obj_t *scr = ui_screen();
    s_tint = lv_obj_create(scr);
    lv_obj_remove_style_all(s_tint);
    lv_obj_set_size(s_tint, 466, 466);
    lv_obj_center(s_tint);
    lv_obj_set_style_bg_color(s_tint, lv_color_hex(0x0F7A2A), 0);
    lv_obj_remove_flag(s_tint, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_tint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(scr, tap_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Prsten brzine 0-200 km/h */
    ui_ring_std(&s_ring, scr, 2.0f);
    static lv_point_precise_t pts[9][2];
    for (int i = 0; i <= 8; i++) {
        const float deg = UI_ARC_START + UI_ARC_SPAN * i / 8;
        const bool major = (i % 2) == 0;
        ui_tick(scr, pts[i], deg, major ? 182 : 187, 192, major ? 3 : 2, major ? UI_SUB : UI_DIM);
        if (major) {
            const float a = deg * 3.14159265f / 180.0f;
            lv_obj_t *l = ui_label(scr, &font_txt, UI_DIM, "", (int32_t)lroundf(168.0f * sinf(a)),
                                   (int32_t)lroundf(-168.0f * cosf(a)));
            lv_label_set_text_fmt(l, "%d", i * 25);
        }
    }

    s_title = ui_title(scr, IC_FLAG, "0-100 KM/H");
    s_time = ui_label(scr, &font_num_xl, UI_TEXT, "0.00", 0, UI_VALUE_Y);
    lv_obj_t *u = ui_label(scr, &font_txt, UI_SUB, "SECONDS", 0, UI_UNIT_Y);
    lv_obj_set_style_text_letter_space(u, 3, 0);

    s_status = ui_chip(scr, 0, 40, 158, 36, &font_txt_b, "");

    s_best = ui_stat(scr, -78, 106, IC_TROPHY, "BEST");
    s_speed = ui_stat(scr, 78, 106, IC_SPEED, "KM/H");

    s_prev_speed = g_vdata.speed_kmh;
    view_refresh();
    perf_update(NULL);
    lv_timer_create(perf_update, UPDATE_MS, NULL);
    return scr;
}
