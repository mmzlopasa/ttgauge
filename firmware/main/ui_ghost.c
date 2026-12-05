#include "ui.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nvs.h"

/* GHOST: nasa maskota - mali robot s vizirom koji zivi od motora:
 *  - hladno ulje: male ledene oci, drhti i trazi da ga zagrijes (COLD OIL / WARM OIL)
 *  - okretaji u crvenom na hladnom ulju: ljut, crveni vizir, trese se, minus bodovi
 *  - toplo ulje: sretan, namiguje; puni gas do crvenog: srca/zvjezdice u ocima, prasak, bodovi
 *  - motor ugasen: spava
 * Bodovi, razina, kilometri i medalje se pamte (NVS).
 *
 * Brzina: glava je jedna gotova slika (RGB565A8), a oci, obrub vizira, vrh antene
 * i sjena su A8 maske koje zaslon sam oboji - crtanje je samo kopiranje kroz masku. */

/* ---- slike (bot_img.c, generira tools/mascot/make_bot.py) ---- */
LV_IMAGE_DECLARE(bot_body);
LV_IMAGE_DECLARE(bot_rim);
LV_IMAGE_DECLARE(bot_eye_pill);
LV_IMAGE_DECLARE(bot_eye_small);
LV_IMAGE_DECLARE(bot_eye_blink);
LV_IMAGE_DECLARE(bot_eye_happy);
LV_IMAGE_DECLARE(bot_eye_sleep);
LV_IMAGE_DECLARE(bot_eye_half);
LV_IMAGE_DECLARE(bot_eye_heart);
LV_IMAGE_DECLARE(bot_eye_star);
LV_IMAGE_DECLARE(bot_eye_angry_l);
LV_IMAGE_DECLARE(bot_eye_angry_r);
LV_IMAGE_DECLARE(bot_tip);
LV_IMAGE_DECLARE(bot_tip_hl);
LV_IMAGE_DECLARE(bot_shadow);

/* geometrija slika (mora odgovarati make_bot.py) */
#define BW 236
#define BH 196
#define HCX 118
#define HCY 104
#define HB 80
#define VCY (HCY + 4)
#define EYE_W 64
#define EYE_H 76
#define EYE_DX 33
#define TIP 34
#define SHW 190
#define SHH 40
#define TOP_PAD 64            /* mjesto iznad glave za antenu */
#define ANT_LEN 44.0f
#define GHOST_DY 10           /* polozaj glave na zaslonu (od sredine) */

#define FRAME_MS 33
#define LOGIC_MS 100
#define NVS_NS "ghost"

/* pragovi */
#define OIL_COLD    60.0f
#define OIL_READY   80.0f
#define OIL_HOT     118.0f
#define RPM_OFF     250.0f
#define RPM_ANGRY   4000.0f
#define RPM_PULL    6000.0f
#define RPM_REARM   4000.0f

typedef enum { M_SLEEP, M_COLD, M_NORMAL, M_HAPPY, M_EXCITED, M_ANGRY, M_HOT } mood_t;

typedef struct {
    uint32_t eye, rim, tip;
} pal_t;

static const pal_t PAL_BLUE = { 0x8CCBFF, 0x2E7BFF, 0xFF2D2D };   /* plave oci, crveni vrh antene (R32) */
static const pal_t PAL_RED = { 0xFF3A3A, 0xFF2D2D, 0xFF2D2D };
static const pal_t PAL_ICE = { 0xCFE6FF, 0x7FB2FF, 0x9CC8FF };
static const pal_t PAL_HOT = { 0xFFA040, 0xFF7A1A, 0xFF7A1A };
static const pal_t PAL_SLEEP = { 0x3F6FC0, 0x1E3F80, 0x5A2020 };
static const pal_t PAL_LOVE = { 0xFF5C8A, 0xFF5C8A, 0xFF2D2D };
static const pal_t PAL_STAR = { 0xFFD050, 0xFFB020, 0xFF2D2D };

/* ---- objekti ---- */
static lv_obj_t *s_scr;
static lv_obj_t *s_ghost;
static lv_obj_t *s_body, *s_rim, *s_eye[2], *s_stem, *s_tip, *s_tip_hl, *s_shadow;
static lv_point_precise_t s_stem_pts[2];
/* antena na opruzi: vrh je u koordinatama zaslona i prati glavu s kasnjenjem */
static float s_tip_x, s_tip_y, s_tip_vx, s_tip_vy;
static bool s_tip_init;
static float s_look, s_look_tgt;
static uint32_t s_look_next, s_happy_until;
static lv_obj_t *s_ring_bg, *s_comet[2];
static lv_obj_t *s_bubble, *s_bubble_lbl, *s_tail;
static lv_point_precise_t s_tail_pts[3];
static lv_obj_t *s_float;
static lv_obj_t *s_lvl, *s_km, *s_med, *s_pts;
static lv_obj_t *s_oil_chip;

#define N_RAYS 14
#define N_SPARK 16
static lv_obj_t *s_ray[N_RAYS];
static lv_point_precise_t s_ray_pts[N_RAYS][2];
static lv_obj_t *s_spark[N_SPARK];
static int16_t s_spark_ang[N_SPARK], s_spark_r[N_SPARK];

/* ---- stanje ---- */
static mood_t s_mood = M_NORMAL;
static uint32_t s_mood_since;
static uint32_t s_points, s_km100, s_medals;   /* km100 = stotine metara */
static float s_km_acc;                           /* djelic od 100 m */
static uint32_t s_saved_pts, s_last_save;
static bool s_pull_armed = true;
static uint32_t s_last_pull;
static int s_combo = 1;
static int s_last_gear;
static float s_rpm_prev;
static float s_pen_acc;
static int s_oil_band = -1;
static uint32_t s_excited_until;
static uint32_t s_bubble_until;
static uint32_t s_angry_nag;
static uint32_t s_burst_t0;
static bool s_burst_on;
static uint32_t s_float_t0;
static bool s_float_on;
static uint32_t s_next_blink, s_blink_until, s_wink_until;
static uint32_t s_seed = 12345;
static bool s_was_running;
static float s_comet_a;
static uint32_t s_ring_col = 0x2E7BFF;
static int s_chip_band = -1;

/* ---------- pomocno ---------- */

static uint32_t rnd(void)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return s_seed >> 8;
}

static lv_obj_t *a8(lv_obj_t *parent, const lv_image_dsc_t *src, uint32_t col, int32_t x, int32_t y)
{
    lv_obj_t *o = lv_image_create(parent);
    lv_image_set_src(o, src);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_image_recolor(o, lv_color_hex(col), 0);
    lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void set_src_if(lv_obj_t *o, const void *src)
{
    if (lv_image_get_src(o) != src) {
        lv_image_set_src(o, src);
    }
}

static void set_col(lv_obj_t *o, uint32_t col)
{
    const lv_color_t c = lv_color_hex(col);
    if (!lv_color_eq(lv_obj_get_style_image_recolor(o, 0), c)) {
        lv_obj_set_style_image_recolor(o, c, 0);
    }
}

/* tekst se mijenja samo kad je stvarno drugaciji (manje nepotrebnog crtanja) */
static void set_txt(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static lv_obj_t *small(lv_obj_t *p, const char *t, int32_t x, int32_t y)
{
    lv_obj_t *l = ui_label(p, &font_txt, UI_SUB, t, x, y);
    lv_obj_set_style_text_letter_space(l, 2, 0);
    return l;
}

/* ---------- oblacic s tekstom ---------- */

static void bubble_show(const char *txt, uint32_t ms, uint32_t border)
{
    lv_label_set_text(s_bubble_lbl, txt);
    lv_obj_set_style_border_color(s_bubble, lv_color_hex(border), 0);
    lv_obj_set_style_line_color(s_tail, lv_color_hex(border), 0);
    lv_obj_remove_flag(s_bubble, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_tail, LV_OBJ_FLAG_HIDDEN);
    s_bubble_until = lv_tick_get() + ms;
}

static void bubble_hide(void)
{
    lv_obj_add_flag(s_bubble, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_tail, LV_OBJ_FLAG_HIDDEN);
}

/* ---------- "+100" koji odleti ---------- */

static void float_show(const char *txt, uint32_t col)
{
    lv_label_set_text(s_float, txt);
    lv_obj_set_style_text_color(s_float, lv_color_hex(col), 0);
    lv_obj_remove_flag(s_float, LV_OBJ_FLAG_HIDDEN);
    s_float_t0 = lv_tick_get();
    s_float_on = true;
}

/* ---------- prasak (zrake + iskre) ---------- */

static void burst_start(void)
{
    s_burst_t0 = lv_tick_get();
    s_burst_on = true;
    for (int i = 0; i < N_SPARK; i++) {
        s_spark_ang[i] = (int16_t)(i * 3600 / N_SPARK + (int)(rnd() % 160) - 80);
        s_spark_r[i] = (int16_t)(150 + rnd() % 60);
        lv_obj_remove_flag(s_spark[i], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < N_RAYS; i++) {
        lv_obj_remove_flag(s_ray[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void burst_step(uint32_t now)
{
    if (!s_burst_on) {
        return;
    }
    const uint32_t t = now - s_burst_t0;
    const float k = t / 700.0f;
    if (k >= 1.0f) {
        s_burst_on = false;
        for (int i = 0; i < N_RAYS; i++) {
            lv_obj_add_flag(s_ray[i], LV_OBJ_FLAG_HIDDEN);
        }
        for (int i = 0; i < N_SPARK; i++) {
            lv_obj_add_flag(s_spark[i], LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    const float e = 1.0f - (1.0f - k) * (1.0f - k);   /* ease out */
    const lv_opa_t op = (lv_opa_t)(255 * (1.0f - k));
    const float cx = 233, cy = 233 + GHOST_DY;
    for (int i = 0; i < N_RAYS; i++) {
        const float a = (float)i * 2.0f * (float)M_PI / N_RAYS + 0.2f;
        const float r0 = 95 + 40 * e, r1 = 120 + 95 * e;
        s_ray_pts[i][0].x = cx + r0 * sinf(a);
        s_ray_pts[i][0].y = cy - r0 * cosf(a);
        s_ray_pts[i][1].x = cx + r1 * sinf(a);
        s_ray_pts[i][1].y = cy - r1 * cosf(a);
        lv_line_set_points(s_ray[i], s_ray_pts[i], 2);
        lv_obj_set_style_line_opa(s_ray[i], op, 0);
    }
    for (int i = 0; i < N_SPARK; i++) {
        const float a = s_spark_ang[i] * (float)M_PI / 1800.0f;
        const float r = 60 + (s_spark_r[i] - 60) * e;
        lv_obj_set_pos(s_spark[i], (int32_t)(cx + r * sinf(a)) - 3, (int32_t)(cy - r * cosf(a)) - 3);
        lv_obj_set_style_bg_opa(s_spark[i], op, 0);
    }
}

/* ---------- bodovi i pamcenje ---------- */

static void load(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    nvs_get_u32(h, "pts", &s_points);
    nvs_get_u32(h, "km", &s_km100);
    nvs_get_u32(h, "med", &s_medals);
    nvs_close(h);
    s_saved_pts = s_points;
}

static void save(void);
void ui_ghost_save_now(void)
{
    save();
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_u32(h, "pts", s_points);
    nvs_set_u32(h, "km", s_km100);
    nvs_set_u32(h, "med", s_medals);
    nvs_commit(h);
    nvs_close(h);
    s_saved_pts = s_points;
}

static uint32_t level_of(uint32_t p)
{
    return 1 + p / 1000;
}

static void add_points(int32_t d)
{
    const uint32_t lvl0 = level_of(s_points);
    if (d < 0 && (uint32_t)(-d) > s_points) {
        s_points = 0;
    } else {
        s_points = (uint32_t)((int32_t)s_points + d);
    }
    if (level_of(s_points) > lvl0) {
        bubble_show("LEVEL\nUP!", 2500, UI_BLUE_LIGHT);
        burst_start();
        s_excited_until = lv_tick_get() + 2000;
    }
}

static void labels_update(void)
{
    char b[24];
    lv_snprintf(b, sizeof(b), "%lu", (unsigned long)level_of(s_points));
    set_txt(s_lvl, b);
    lv_snprintf(b, sizeof(b), "%lu", (unsigned long)(s_km100 / 10));
    set_txt(s_km, b);
    lv_snprintf(b, sizeof(b), "%lu", (unsigned long)s_medals);
    set_txt(s_med, b);
    /* 12,575 */
    const unsigned long p = s_points;
    if (p >= 1000000) {
        lv_snprintf(b, sizeof(b), "%lu,%03lu,%03lu", p / 1000000, (p / 1000) % 1000, p % 1000);
    } else if (p >= 1000) {
        lv_snprintf(b, sizeof(b), "%lu,%03lu", p / 1000, p % 1000);
    } else {
        lv_snprintf(b, sizeof(b), "%lu", p);
    }
    set_txt(s_pts, b);
}

/* ---------- logika (radi stalno, i kad ekran nije prikazan) ---------- */

static int oil_band(float oil)
{
    if (oil < OIL_COLD) {
        return 0;
    }
    if (oil < OIL_READY) {
        return 1;
    }
    if (oil < OIL_HOT) {
        return 2;
    }
    return 3;
}

static void logic_cb(lv_timer_t *t)
{
    (void)t;
    const uint32_t now = lv_tick_get();
    const float rpm = g_vdata.rpm, oil = g_vdata.oil_c;
    const bool running = rpm > RPM_OFF;
    const bool warm = oil >= OIL_READY;

    /* kilometri: 1 bod svakih 100 m */
    s_km_acc += g_vdata.speed_kmh * (LOGIC_MS / 3600000.0f) * 10.0f;
    while (s_km_acc >= 1.0f) {
        s_km_acc -= 1.0f;
        s_km100++;
        add_points(1);
    }

    /* puni potez do crvenog na toplom ulju */
    if (warm && rpm > RPM_PULL && s_pull_armed) {
        s_pull_armed = false;
        s_combo = (now - s_last_pull < 30000 && s_last_pull) ? (s_combo < 4 ? s_combo + 1 : 4) : 1;
        s_last_pull = now;
        add_points(100 * s_combo);
        s_medals++;
        char b[12];
        lv_snprintf(b, sizeof(b), "+%d", 100 * s_combo);
        float_show(b, 0xFFB020);
        burst_start();
        s_excited_until = now + 2200;
        if (s_combo > 1) {
            char m[20];
            lv_snprintf(m, sizeof(m), "POINTS\nx%d", s_combo);
            bubble_show(m, 2200, 0xFFB020);
        }
    }
    if (rpm < RPM_REARM) {
        s_pull_armed = true;
    }

    /* brza promjena u visu brzinu na visokim okretajima */
    const int gear = g_vdata.gear;
    if (warm && gear > s_last_gear && s_last_gear > 0 && s_rpm_prev > 5000.0f) {
        add_points(50);
        float_show("+50", UI_BLUE_LIGHT);
    }
    s_last_gear = gear;
    s_rpm_prev = rpm;

    /* kazna: visoki okretaji na hladnom ulju */
    if (rpm > RPM_ANGRY && oil < 70.0f) {
        s_pen_acc += LOGIC_MS;
        if (s_pen_acc >= 1000.0f) {
            s_pen_acc -= 1000.0f;
            add_points(-5);
            float_show("-5", UI_RED);
        }
        if (now > s_angry_nag) {
            bubble_show((now / 3000) % 2 ? "EASY!" : "COLD\nOIL!", 1800, UI_RED);
            s_angry_nag = now + 3000;
        }
    } else {
        s_pen_acc = 0;
    }

    /* rijeci prema temperaturi ulja (na promjenu) */
    const int band = oil_band(oil);
    if (band != s_oil_band && running) {
        static const char *const W[4] = { "COLD\nOIL", "WARM\nOIL", "OIL\nREADY!", "HOT\nOIL!" };
        const uint32_t C[4] = { 0x8FB8FF, UI_BLUE_LIGHT, UI_BLUE_LIGHT, 0xFF7A1A };
        bubble_show(W[band], 2600, C[band]);
        s_oil_band = band;
    }
    static const char *const CHIP[4] = { "COLD OIL", "WARM OIL", "OIL READY", "HOT OIL" };
    char cb[32];
    lv_snprintf(cb, sizeof(cb), "%s  %d\xC2\xB0", CHIP[band], (int)lroundf(oil));
    set_txt(s_oil_chip, cb);
    if (band != s_chip_band) {
        s_chip_band = band;
        lv_obj_set_style_text_color(s_oil_chip,
                                    lv_color_hex(band == 0 ? 0x8FB8FF : band == 3 ? 0xFF7A1A : UI_BLUE_LIGHT), 0);
    }

    /* motor ugasen / upaljen */
    if (s_was_running && !running) {
        bubble_show("BYE!", 2500, UI_BLUE_LIGHT);
        save();
    } else if (!s_was_running && running && now > 3000) {
        bubble_show("LET'S\nGO!", 2000, UI_BLUE_LIGHT);
    }
    s_was_running = running;

    /* raspolozenje */
    mood_t m;
    if (!running) {
        m = M_SLEEP;
    } else if (rpm > RPM_ANGRY && oil < 70.0f) {
        m = M_ANGRY;
    } else if (now < s_excited_until) {
        m = M_EXCITED;
    } else if (oil >= OIL_HOT) {
        m = M_HOT;
    } else if (oil < OIL_COLD) {
        m = M_COLD;
    } else if (warm) {
        m = M_HAPPY;
    } else {
        m = M_NORMAL;
    }
    if (m != s_mood) {
        s_mood = m;
        s_mood_since = now;
    }

    labels_update();

    if (now - s_last_save > 30000) {
        s_last_save = now;
        if (s_points != s_saved_pts) {
            save();
        }
    }
}

/* ---------- animacija (samo dok je ekran prikazan) ---------- */

static void frame_cb(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr) {
        return;
    }
    const uint32_t now = lv_tick_get();
    const float ts = now / 1000.0f;

    /* polozaj: lebdenje, a po raspolozenju drhtanje ili tresenje */
    float dx = 0, dy = 0;
    int frame = ((now / 320) % 2) ? 1 : 0;      /* lepršanje donjeg ruba */
    switch (s_mood) {
    case M_SLEEP:
        dy = 4.0f * sinf(ts * 1.6f);
        frame = 0;
        break;
    case M_COLD:
        dy = 5.0f * sinf(ts * 3.0f);
        dx = ((now / 40) % 2) ? 1.5f : -1.5f;    /* drhti */
        break;
    case M_ANGRY:
        dx = (float)((int)(rnd() % 7) - 3);
        dy = (float)((int)(rnd() % 5) - 2);
        frame = 0;
        break;
    case M_EXCITED:
        dy = -6.0f + 9.0f * fabsf(sinf(ts * 9.0f));
        frame = ((now / 180) % 2) ? 2 : 1;      /* ruke gore-dolje */
        break;
    default:
        dy = 7.0f * sinf(ts * 2.4f);
        break;
    }
    lv_obj_align(s_ghost, LV_ALIGN_CENTER, (int32_t)lroundf(dx), GHOST_DY - TOP_PAD / 2 + (int32_t)lroundf(dy));
    (void)frame;

    /* sjena: manja i blijeda kad je glava visoko */
    lv_obj_set_style_image_opa(s_shadow, (lv_opa_t)(200 - (int)(dy < 0 ? -dy * 6 : 0) - (s_mood == M_SLEEP ? 60 : 0)), 0);

    /* boje po raspolozenju */
    const pal_t *p = &PAL_BLUE;
    if (s_mood == M_ANGRY) {
        p = &PAL_RED;
    } else if (s_mood == M_COLD) {
        p = &PAL_ICE;
    } else if (s_mood == M_HOT) {
        p = &PAL_HOT;
    } else if (s_mood == M_SLEEP) {
        p = &PAL_SLEEP;
    } else if (s_mood == M_EXCITED) {
        p = ((now / 600) % 2) ? &PAL_LOVE : &PAL_STAR;
    }
    set_col(s_rim, p->rim);
    set_col(s_eye[0], p->eye);
    set_col(s_eye[1], p->eye);
    set_col(s_tip, p->tip);

    /* vrh antene: tihi puls, kod ljutnje brzo trepce */
    lv_opa_t top = 255;
    if (s_mood == M_ANGRY) {
        top = ((now / 120) % 2) ? 255 : 90;
    } else if (s_mood == M_SLEEP) {
        top = (lv_opa_t)(110 + 60 * sinf(ts * 1.2f));
    } else {
        top = (lv_opa_t)(205 + 50 * sinf(ts * 2.0f));
    }
    lv_obj_set_style_image_opa(s_tip, top, 0);

    /* antena: opruga (vrh kasni za glavom i njise se) */
    {
        /* polozaj glave na zaslonu izracunat iz istog pomaka kao lv_obj_align gore */
        const float ox = 233.0f - BW / 2.0f + dx, oy = 233.0f - (BH + TOP_PAD) / 2.0f + GHOST_DY - TOP_PAD / 2 + dy;
        const float bx = ox + HCX, by = oy + TOP_PAD + HCY - HB + 1;
        float lean = 5.0f + 2.5f * sinf(ts * 1.7f);
        if (s_mood == M_ANGRY) {
            lean += (float)((int)(rnd() % 9) - 4);
        }
        const float tx = bx + lean, ty = by - ANT_LEN;
        if (!s_tip_init) {
            s_tip_x = tx;
            s_tip_y = ty;
            s_tip_init = true;
        }
        const float k = 0.22f, damp = 0.72f;
        s_tip_vx = (s_tip_vx + (tx - s_tip_x) * k) * damp;
        s_tip_vy = (s_tip_vy + (ty - s_tip_y) * k) * damp;
        s_tip_x += s_tip_vx;
        s_tip_y += s_tip_vy;
        /* duljina antene ostaje ista */
        float vx = s_tip_x - bx, vy = s_tip_y - by;
        const float len = sqrtf(vx * vx + vy * vy);
        if (len > 1.0f) {
            vx = vx / len * ANT_LEN;
            vy = vy / len * ANT_LEN;
            s_tip_x = bx + vx;
            s_tip_y = by + vy;
        }
        const float lx = HCX + vx, ly = TOP_PAD + HCY - HB + 1 + vy;
        s_stem_pts[0].x = HCX;
        s_stem_pts[0].y = TOP_PAD + HCY - HB + 3;
        s_stem_pts[1].x = lx;
        s_stem_pts[1].y = ly + 5;
        lv_line_set_points(s_stem, s_stem_pts, 2);
        lv_obj_set_pos(s_tip, (int32_t)lroundf(lx) - TIP / 2, (int32_t)lroundf(ly) - TIP / 2);
        lv_obj_set_pos(s_tip_hl, (int32_t)lroundf(lx) - TIP / 2, (int32_t)lroundf(ly) - TIP / 2);
    }

    /* oci: gledanje okolo, treptanje, izrazi */
    if (now > s_look_next) {
        const int r = (int)(rnd() % 5);
        s_look_tgt = r == 0 ? -7.0f : r == 1 ? 7.0f : 0.0f;
        s_look_next = now + 1500 + rnd() % 2500;
    }
    if (s_mood == M_ANGRY || s_mood == M_SLEEP || s_mood == M_EXCITED) {
        s_look_tgt = 0;
    }
    s_look += (s_look_tgt - s_look) * 0.25f;

    if (now > s_next_blink) {
        s_blink_until = now + 120;
        s_next_blink = now + 2200 + rnd() % 3000;
        if (s_mood == M_HAPPY) {
            const uint32_t r = rnd() % 3;
            if (r == 0) {
                s_wink_until = now + 650;
            } else if (r == 1) {
                s_happy_until = now + 1400;
            }
        }
    }
    const void *e0 = &bot_eye_pill, *e1 = &bot_eye_pill;
    switch (s_mood) {
    case M_SLEEP:
        e0 = e1 = &bot_eye_sleep;
        break;
    case M_COLD:
        e0 = e1 = &bot_eye_small;
        break;
    case M_ANGRY:
        e0 = &bot_eye_angry_l;
        e1 = &bot_eye_angry_r;
        break;
    case M_HOT:
        e0 = e1 = &bot_eye_half;
        break;
    case M_EXCITED:
        e0 = e1 = ((now / 600) % 2) ? (const void *)&bot_eye_heart : (const void *)&bot_eye_star;
        break;
    case M_HAPPY:
        if (now < s_wink_until) {
            e0 = &bot_eye_happy;
        } else if (now < s_happy_until) {
            e0 = e1 = &bot_eye_happy;
        }
        break;
    default:
        break;
    }
    if (now < s_blink_until && (e0 == &bot_eye_pill || e0 == &bot_eye_small || e0 == &bot_eye_half)) {
        e0 = e1 = &bot_eye_blink;
    }
    set_src_if(s_eye[0], e0);
    set_src_if(s_eye[1], e1);
    /* srca i zvjezdice malo "pulsiraju" gore-dolje */
    const int32_t ey = TOP_PAD + VCY - EYE_H / 2 + (s_mood == M_EXCITED ? (int32_t)(2.0f * sinf(ts * 12.0f)) : 0)
                       + (s_mood == M_COLD ? 2 : 0);
    const int32_t lk = (int32_t)lroundf(s_look);
    lv_obj_set_pos(s_eye[0], HCX - EYE_DX - EYE_W / 2 + lk, ey);
    lv_obj_set_pos(s_eye[1], HCX + EYE_DX - EYE_W / 2 + lk, ey);

    /* spavanje: Zzz */
    if (s_mood == M_SLEEP && now > s_bubble_until) {
        bubble_show("Zzz", 2500, 0x6F8FC8);
    }
    if (now > s_bubble_until) {
        bubble_hide();
    }

    /* "+100" leti gore i nestaje */
    if (s_float_on) {
        const float k = (now - s_float_t0) / 1000.0f;
        if (k >= 1.0f) {
            s_float_on = false;
            lv_obj_add_flag(s_float, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_align(s_float, LV_ALIGN_CENTER, 128, -78 - (int32_t)(50 * k));
            lv_obj_set_style_text_opa(s_float, (lv_opa_t)(255 * (1.0f - k * k)), 0);
        }
    }

    burst_step(now);

    /* rub: dvije svjetlece "komete" kruze; brze kad je ljut ili sretan */
    float speed = 70.0f;
    if (s_mood == M_ANGRY) {
        speed = 260.0f;
    } else if (s_mood == M_EXCITED) {
        speed = 200.0f;
    } else if (s_mood == M_SLEEP) {
        speed = 25.0f;
    }
    s_comet_a = fmodf(s_comet_a + speed * FRAME_MS / 1000.0f, 360.0f);
    const uint32_t cc = s_mood == M_ANGRY ? UI_RED : (s_mood == M_HOT ? 0xFF7A1A : UI_BLUE);
    for (int i = 0; i < 2; i++) {
        const int a0 = (int)s_comet_a + i * 180;
        lv_arc_set_angles(s_comet[i], (lv_value_precise_t)(a0 % 360), (lv_value_precise_t)((a0 + 70) % 360));
    }
    if (cc != s_ring_col) {   /* boja samo na promjenu (inace bi se cijeli rub crtao svaki put) */
        s_ring_col = cc;
        for (int i = 0; i < 2; i++) {
            lv_obj_set_style_arc_color(s_comet[i], lv_color_hex(cc), LV_PART_INDICATOR);
        }
        lv_obj_set_style_arc_color(s_ring_bg, lv_color_hex(cc), LV_PART_MAIN);
    }
}

/* ---------- izgradnja ---------- */

static lv_obj_t *ring_arc(lv_obj_t *p, int32_t w, lv_opa_t opa)
{
    lv_obj_t *a = lv_arc_create(p);
    lv_obj_remove_style_all(a);
    lv_obj_set_size(a, 458, 458);
    lv_obj_center(a);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_obj_set_style_arc_width(a, w, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, w, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, opa, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    return a;
}

void ui_ghost_stats(uint32_t *pts, uint32_t *km, uint32_t *med)
{
    *pts = s_points;
    *km = s_km100 / 10;
    *med = s_medals;
}

lv_obj_t *ui_ghost_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);

    load();

    /* rub */
    s_ring_bg = ring_arc(s_scr, 2, LV_OPA_40);
    lv_obj_set_style_arc_color(s_ring_bg, lv_color_hex(UI_BLUE), LV_PART_MAIN);
    for (int i = 0; i < 2; i++) {
        s_comet[i] = ring_arc(s_scr, 5, LV_OPA_TRANSP);
        lv_obj_set_style_arc_color(s_comet[i], lv_color_hex(UI_BLUE), LV_PART_INDICATOR);
        lv_arc_set_angles(s_comet[i], i * 180, i * 180 + 70);
    }

    /* prasak (ispod duha) */
    for (int i = 0; i < N_RAYS; i++) {
        s_ray[i] = lv_line_create(s_scr);
        lv_obj_set_style_line_width(s_ray[i], i % 2 ? 4 : 7, 0);
        lv_obj_set_style_line_rounded(s_ray[i], true, 0);
        lv_obj_set_style_line_color(s_ray[i], lv_color_hex(i % 3 == 0 ? 0xFFB020 : UI_BLUE_LIGHT), 0);
        lv_obj_add_flag(s_ray[i], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < N_SPARK; i++) {
        lv_obj_t *o = lv_obj_create(s_scr);
        lv_obj_remove_style_all(o);
        lv_obj_set_size(o, i % 3 ? 5 : 7, i % 3 ? 5 : 7);
        lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(o, lv_color_hex(i % 2 ? 0xFFD060 : UI_TEXT), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        s_spark[i] = o;
    }

    /* sjena na "podu" (ne pomice se s glavom) */
    s_shadow = a8(s_scr, &bot_shadow, 0x2A3348, 0, 0);
    lv_obj_align(s_shadow, LV_ALIGN_CENTER, 0, GHOST_DY + HB + 22);

    /* robot */
    s_ghost = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_ghost);
    lv_obj_set_size(s_ghost, BW, BH + TOP_PAD);
    lv_obj_align(s_ghost, LV_ALIGN_CENTER, 0, GHOST_DY - TOP_PAD / 2);
    lv_obj_remove_flag(s_ghost, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s_stem = lv_line_create(s_ghost);
    lv_obj_set_style_line_width(s_stem, 4, 0);
    lv_obj_set_style_line_rounded(s_stem, true, 0);
    lv_obj_set_style_line_color(s_stem, lv_color_hex(0xA9B0BE), 0);
    s_stem_pts[0].x = HCX;
    s_stem_pts[0].y = TOP_PAD + HCY - HB + 3;
    s_stem_pts[1].x = HCX + 5;
    s_stem_pts[1].y = TOP_PAD + HCY - HB - (int)ANT_LEN;
    lv_line_set_points(s_stem, s_stem_pts, 2);
    s_body = lv_image_create(s_ghost);
    lv_image_set_src(s_body, &bot_body);
    lv_obj_set_pos(s_body, 0, TOP_PAD);
    lv_obj_remove_flag(s_body, LV_OBJ_FLAG_CLICKABLE);
    s_rim = a8(s_ghost, &bot_rim, PAL_BLUE.rim, 0, TOP_PAD);
    s_eye[0] = a8(s_ghost, &bot_eye_pill, PAL_BLUE.eye, HCX - EYE_DX - EYE_W / 2, TOP_PAD + VCY - EYE_H / 2);
    s_eye[1] = a8(s_ghost, &bot_eye_pill, PAL_BLUE.eye, HCX + EYE_DX - EYE_W / 2, TOP_PAD + VCY - EYE_H / 2);
    s_tip = a8(s_ghost, &bot_tip, PAL_BLUE.tip, HCX + 5 - TIP / 2, TOP_PAD + HCY - HB - (int)ANT_LEN - TIP / 2);
    s_tip_hl = a8(s_ghost, &bot_tip_hl, 0xFFFFFF, HCX + 5 - TIP / 2, TOP_PAD + HCY - HB - (int)ANT_LEN - TIP / 2);

    /* podaci oko duha */
    small(s_scr, "LEVEL", 0, -196);
    s_lvl = ui_label(s_scr, &font_txt_b, UI_BLUE_LIGHT, "1", 0, -174);
    s_km = ui_label(s_scr, &font_txt_b, UI_TEXT, "0", -172, -6);
    small(s_scr, "KM", -172, 16);
    s_med = ui_label(s_scr, &font_txt_b, UI_TEXT, "0", 172, -6);
    small(s_scr, "MEDALS", 172, 16);
    s_pts = ui_label(s_scr, &font_num_m, UI_TEXT, "0", 0, 156);
    small(s_scr, "POINTS", 0, 184);
    s_oil_chip = ui_label(s_scr, &font_txt, UI_BLUE_LIGHT, "", 0, 128);
    lv_obj_set_style_text_letter_space(s_oil_chip, 1, 0);

    /* oblacic */
    s_bubble = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_bubble);
    lv_obj_set_size(s_bubble, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(s_bubble, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_bubble, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_bubble, 3, 0);
    lv_obj_set_style_border_color(s_bubble, lv_color_hex(UI_TEXT), 0);
    lv_obj_set_style_radius(s_bubble, 14, 0);
    lv_obj_set_style_pad_hor(s_bubble, 12, 0);
    lv_obj_set_style_pad_ver(s_bubble, 7, 0);
    lv_obj_remove_flag(s_bubble, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(s_bubble, LV_ALIGN_CENTER, -128, -128);
    s_bubble_lbl = lv_label_create(s_bubble);
    lv_obj_set_style_text_font(s_bubble_lbl, &font_txt_b, 0);
    lv_obj_set_style_text_color(s_bubble_lbl, lv_color_hex(UI_TEXT), 0);
    lv_obj_set_style_text_align(s_bubble_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(s_bubble_lbl, -3, 0);
    lv_label_set_text(s_bubble_lbl, "");
    s_tail = lv_line_create(s_scr);
    s_tail_pts[0].x = 233 - 112;
    s_tail_pts[0].y = 233 - 104;
    s_tail_pts[1].x = 233 - 96;
    s_tail_pts[1].y = 233 - 84;
    s_tail_pts[2].x = 233 - 96;
    s_tail_pts[2].y = 233 - 104;
    lv_line_set_points(s_tail, s_tail_pts, 2);
    lv_obj_set_style_line_width(s_tail, 3, 0);
    lv_obj_set_style_line_rounded(s_tail, true, 0);
    bubble_hide();

    s_float = ui_label(s_scr, &font_txt_b, 0xFFB020, "", 118, -40);
    lv_obj_add_flag(s_float, LV_OBJ_FLAG_HIDDEN);

    labels_update();
    s_next_blink = 2000;
    lv_timer_create(logic_cb, LOGIC_MS, NULL);
    lv_timer_create(frame_cb, FRAME_MS, NULL);
    return s_scr;
}
