#include "ui.h"
#include "ui_theme.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Animacija paljenja (vlastita koreografija):
 *   iskra u sredini -> udarni val (plavi + crveni prsten, bljesak)
 *   -> segmentirani rub se puni u krug -> "AUDI" se ispisuje slovo po slovo
 *   -> veliki "TT" udari u ekran uz bljesak rubova -> crta i "3.2 V6 QUATTRO".
 * Ako postoji boot slika s mobitela, ona dolazi umjesto teksta. */

#define N_SPARK 18

typedef struct {
    lv_obj_t *o;
    int16_t ang10;   /* kut x10 */
    int16_t r_end;
} spark_t;

static spark_t *s_sp;     /* u PSRAM-u (malloc), ne trosi internu memoriju */
static ui_ring_t *s_ring;
static lv_obj_t *s_audi, *s_sub;
static const char *const AUDI_TXT = "AUDI";
static const char *const SUB_TXT = "3.2 V6 QUATTRO";

/* ---------- pomocno ---------- */

/* Prozirnost bez "opa" stila na objektu: opa stil tjera LVGL da objekt crta u
 * zaseban sloj (spora kopija), a ovdje mijenjamo samo boju dijela koji se crta. */
static void fade(lv_obj_t *o, int32_t v)
{
    const lv_opa_t a = (lv_opa_t)LV_CLAMP(0, v, 255);
    if (lv_obj_check_type(o, &lv_label_class)) {
        lv_obj_set_style_text_opa(o, a, 0);
    } else if (lv_obj_check_type(o, &lv_image_class)) {
        lv_obj_set_style_image_opa(o, a, 0);
    } else if (lv_obj_check_type(o, &lv_arc_class)) {
        lv_obj_set_style_arc_opa(o, a, LV_PART_MAIN);
    } else if (lv_obj_get_style_border_width(o, 0) > 0) {
        lv_obj_set_style_border_opa(o, a, 0);
    } else {
        lv_obj_set_style_bg_opa(o, a, 0);
        lv_obj_set_style_shadow_opa(o, a, 0);
    }
}

static lv_obj_t *dot(lv_obj_t *p, int32_t d, uint32_t col)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    /* cijeli zaslon: obican pravokutnik (krug tog promjera je skup za crtanje) */
    lv_obj_set_style_radius(o, d >= 466 ? 0 : LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(o);
    fade(o, 0);
    return o;
}

static lv_obj_t *ring(lv_obj_t *p, int32_t bw, uint32_t col)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, 10, 10);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(o, bw, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(col), 0);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(o);
    fade(o, 0);
    return o;
}

static void anim(void *var, lv_anim_exec_xcb_t cb, int32_t from, int32_t to, uint32_t delay, uint32_t dur,
                 lv_anim_path_cb_t path)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, var);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_delay(&a, delay);
    lv_anim_set_duration(&a, dur);
    lv_anim_set_path_cb(&a, path ? path : lv_anim_path_linear);
    lv_anim_set_early_apply(&a, false); /* vrijednost tek kad animacija krene */
    lv_anim_start(&a);
}

/* ---------- animacijske funkcije ---------- */

static void a_opa(void *o, int32_t v)
{
    fade(o, v);
}

static void a_size(void *o, int32_t v)
{
    lv_obj_set_size(o, v, v);
    lv_obj_center(o);
}

/* Prsten koji se siri i gasi: v = 0..1000 */
static void a_wave(void *o, int32_t v)
{
    const int32_t d = 16 + (int32_t)((466 - 16) * v / 1000);
    lv_obj_set_size(o, d, d);
    lv_obj_center(o);
    fade(o, 255 - 255 * v / 1000);
}

/* Iskra leti od sredine prema van i gasi se: v = 0..1000 */
static void a_spark(void *p, int32_t v)
{
    spark_t *s = p;
    const float a = s->ang10 * (float)M_PI / 1800.0f;
    const float r = 6 + (s->r_end - 6) * (v / 1000.0f);
    lv_obj_align(s->o, LV_ALIGN_CENTER, (int32_t)lroundf(r * sinf(a)), (int32_t)lroundf(-r * cosf(a)));
    fade(s->o, v < 120 ? v * 255 / 120 : 255 - (v - 120) * 255 / 880);
}

static void a_ring(void *r, int32_t v)
{
    ui_ring_set(r, v / 1000.0f);
}

static void type_text(lv_obj_t *l, const char *full, int32_t n)
{
    char b[24];
    const int len = (int)strlen(full);
    if (n > len) {
        n = len;
    }
    memcpy(b, full, (size_t)n);
    b[n] = 0;
    lv_label_set_text(l, b);
}

/* Label fiksne sirine (puni tekst) poravnat ulijevo: slova se pojavljuju
 * na svom konacnom mjestu, tekst ne "pliva" dok se ispisuje. */
static lv_obj_t *type_label(lv_obj_t *scr, const lv_font_t *f, uint32_t col, const char *full, int ls, int32_t y)
{
    lv_obj_t *l = ui_label(scr, f, col, full, 0, y);
    lv_obj_set_style_text_letter_space(l, ls, 0);
    lv_obj_update_layout(l);
    lv_obj_set_width(l, lv_obj_get_width(l));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(l, "");
    return l;
}

static void a_audi(void *l, int32_t v)
{
    type_text(l, AUDI_TXT, v);
}

static void a_sub(void *l, int32_t v)
{
    type_text(l, SUB_TXT, v);
}

/* Udar logotipa: pada odozgo i pojavljuje se (bez skaliranja - skaliranje je sporo) */
static void a_slam(void *o, int32_t v)
{
    lv_obj_set_style_translate_y(o, -46 * (1000 - v) / 1000, 0);
    fade(o, LV_MIN(255, v * 255 / 500));
}

static void a_show(void *o, int32_t v)
{
    (void)v;
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void a_width(void *o, int32_t v)
{
    lv_obj_set_width(o, v);
}

/* ---------- glavno ---------- */

static void burst(lv_obj_t *scr, spark_t *sp, int n, uint32_t delay, int r_min, int r_max, uint32_t seed)
{
    for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        const int jitter = (int)((seed >> 16) % 160) - 80;
        sp[i].ang10 = (int16_t)(i * 3600 / n + jitter);
        sp[i].r_end = (int16_t)(r_min + (int)((seed >> 8) % (uint32_t)(r_max - r_min)));
        const bool red = (i % 3) == 0;
        sp[i].o = dot(scr, (i % 4) == 0 ? 5 : 3, red ? UI_RED : (i % 2 ? UI_TEXT : UI_BLUE_LIGHT));
        anim(&sp[i], a_spark, 0, 1000, delay + (uint32_t)((seed >> 4) % 140), 420 + (uint32_t)((seed >> 12) % 260),
             lv_anim_path_ease_out);
    }
}

void ui_intro_start(lv_obj_t *scr, const void *custom_img)
{
    if (!s_sp) {
        s_sp = calloc(N_SPARK * 2, sizeof(spark_t));
        s_ring = calloc(1, sizeof(ui_ring_t));
    }
    if (!s_sp || !s_ring) {
        return; /* bez animacije, ali paljenje ide dalje */
    }
    /* 1) Iskra (0 - 600 ms) */
    lv_obj_t *core = dot(scr, 4, UI_TEXT);
    lv_obj_set_style_shadow_width(core, 24, 0);
    lv_obj_set_style_shadow_color(core, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_shadow_opa(core, LV_OPA_COVER, 0);
    anim(core, a_opa, 0, 255, 80, 200, NULL);
    anim(core, a_size, 4, 14, 80, 480, lv_anim_path_ease_in);
    anim(core, a_opa, 255, 0, 640, 260, NULL);
    burst(scr, &s_sp[0], N_SPARK / 2, 150, 25, 70, 7);

    /* 2) Udarni val i bljesak (600 - 1300 ms) */
    lv_obj_t *flash = dot(scr, 466, UI_BLUE_DEEP);
    anim(flash, a_opa, 0, 150, 600, 120, NULL);
    anim(flash, a_opa, 150, 0, 720, 520, lv_anim_path_ease_out);
    lv_obj_t *w1 = ring(scr, 4, UI_BLUE);
    anim(w1, a_wave, 0, 1000, 600, 620, lv_anim_path_ease_out);
    lv_obj_t *w2 = ring(scr, 2, UI_RED);
    anim(w2, a_wave, 0, 1000, 720, 700, lv_anim_path_ease_out);
    burst(scr, &s_sp[N_SPARK / 2], N_SPARK + N_SPARK / 2, 620, 120, 220, 99);

    /* 3) Rub se puni u krug (1000 - 2000 ms) */
    lv_obj_t *rc = lv_obj_create(scr);   /* rub je skriven do svog trenutka */
    lv_obj_remove_style_all(rc);
    lv_obj_set_size(rc, 466, 466);
    lv_obj_center(rc);
    lv_obj_remove_flag(rc, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(rc, LV_OBJ_FLAG_HIDDEN);
    anim(rc, a_show, 1, 1, 980, 1, NULL);
    ui_ring_create(s_ring, rc, 72, 0, 360, UI_SEG_R_IN, UI_SEG_R_OUT, UI_SEG_W, 0.8f, true);
    ui_ring_set(s_ring, 0);
    anim(s_ring, a_ring, 0, 1000, 1000, 1000, lv_anim_path_ease_in_out);

    /* 4) AUDI slovo po slovo (1150 - 1650 ms) */
    s_audi = type_label(scr, &font_txt_b, UI_TEXT, AUDI_TXT, 12, -96);
    anim(s_audi, a_audi, 0, 4, 1150, 500, NULL);

    /* 5) Udar logotipa (1900 ms) */
    lv_obj_t *logo;
    if (custom_img) {
        logo = lv_image_create(scr);
        lv_image_set_src(logo, custom_img);
        lv_obj_center(logo);
        lv_obj_move_to_index(logo, 0); /* slika je pozadina, rub ide preko */
        fade(logo, 0);
        lv_obj_add_flag(s_audi, LV_OBJ_FLAG_HIDDEN);
        anim(logo, a_opa, 0, 255, 1900, 500, lv_anim_path_ease_out);
    } else {
        logo = ui_label(scr, &font_logo, UI_TEXT, "TT", 0, -14);
        lv_obj_set_style_text_letter_space(logo, -4, 0);
        fade(logo, 0);
        anim(logo, a_slam, 0, 1000, 1900, 260, lv_anim_path_ease_in);
    }

    /* bljesak kod udara: puni plavi luk + bijeli val */
    lv_obj_t *hit = lv_arc_create(scr);
    lv_obj_remove_style_all(hit);
    lv_obj_set_size(hit, 2 * UI_SEG_R_OUT + 16, 2 * UI_SEG_R_OUT + 16);
    lv_obj_center(hit);
    lv_arc_set_bg_angles(hit, 0, 360);
    lv_obj_set_style_arc_width(hit, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_color(hit, lv_color_hex(UI_BLUE_LIGHT), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(hit, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    fade(hit, 0);
    anim(hit, a_opa, 255, 0, 2160, 650, lv_anim_path_ease_out);
    lv_obj_t *w3 = ring(scr, 3, UI_TEXT);
    anim(w3, a_wave, 250, 1000, 2160, 450, lv_anim_path_ease_out);
    lv_obj_t *flash2 = dot(scr, 466, UI_BLUE);
    anim(flash2, a_opa, 90, 0, 2160, 380, lv_anim_path_ease_out);

    if (!custom_img) {
        /* 6) Crta (plava | crvena) i podnaslov (2300 - 3100 ms) */
        lv_obj_t *bl = lv_obj_create(scr);
        lv_obj_remove_style_all(bl);
        lv_obj_set_size(bl, 0, 3);
        lv_obj_set_style_bg_color(bl, lv_color_hex(UI_BLUE), 0);
        lv_obj_set_style_bg_opa(bl, LV_OPA_COVER, 0);
        lv_obj_align(bl, LV_ALIGN_RIGHT_MID, -233, 58);
        lv_obj_t *rd = lv_obj_create(scr);
        lv_obj_remove_style_all(rd);
        lv_obj_set_size(rd, 0, 3);
        lv_obj_set_style_bg_color(rd, lv_color_hex(UI_RED), 0);
        lv_obj_set_style_bg_opa(rd, LV_OPA_COVER, 0);
        lv_obj_align(rd, LV_ALIGN_LEFT_MID, 233, 58);
        anim(bl, a_width, 0, 74, 2300, 380, lv_anim_path_ease_out);
        anim(rd, a_width, 0, 74, 2300, 380, lv_anim_path_ease_out);

        s_sub = type_label(scr, &font_txt, UI_SUB, SUB_TXT, 4, 84);
        anim(s_sub, a_sub, 0, (int32_t)strlen(SUB_TXT), 2450, 650, NULL);
    }

    /* kraj: kratko zatamnjenje u crno, pa prvi ekran */
    lv_obj_t *cover = dot(scr, 466, 0x000000);
    anim(cover, a_opa, 0, 255, UI_BOOT_MS - 320, 300, lv_anim_path_ease_in);
}
