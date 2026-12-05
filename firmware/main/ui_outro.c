#include "ui.h"
#include "ui_theme.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Odjava pri gasenju auta (zrcalo animacije paljenja, ~3.2 s):
 *   zavrsna slika paljenja (rub, TT, AUDI) -> "GOODBYE" se ispise
 *   -> rub se prazni unatrag -> TT odlazi gore i gasi se
 *   -> iskre se skupe u sredinu -> zadnja tocka svjetla se ugasi. */

#define N_SPARK 16

typedef struct {
    lv_obj_t *o;
    int16_t ang10;
    int16_t r0;
} spark_t;

static spark_t *s_sp;
static ui_ring_t *s_ring;
static const char *const BYE_TXT = "GOODBYE";
static const char *const SUB_TXT = "SEE YOU SOON";

static void fade(lv_obj_t *o, int32_t v)
{
    const lv_opa_t a = (lv_opa_t)LV_CLAMP(0, v, 255);
    if (lv_obj_check_type(o, &lv_label_class)) {
        lv_obj_set_style_text_opa(o, a, 0);
    } else {
        lv_obj_set_style_bg_opa(o, a, 0);
    }
}

static lv_obj_t *dot(lv_obj_t *p, int32_t d, uint32_t col, lv_opa_t opa)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(o);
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
    lv_anim_set_early_apply(&a, false);
    lv_anim_start(&a);
}

static void a_opa(void *o, int32_t v)
{
    fade(o, v);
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

static void a_bye(void *l, int32_t v)
{
    type_text(l, BYE_TXT, v);
}

static void a_sub(void *l, int32_t v)
{
    type_text(l, SUB_TXT, v);
}

/* AUDI se brise slovo po slovo s kraja */
static void a_audi_out(void *l, int32_t v)
{
    type_text(l, "AUDI", v);
}

/* TT odlazi gore i gasi se */
static void a_lift(void *o, int32_t v)
{
    lv_obj_set_style_translate_y(o, -40 * v / 1000, 0);
    fade(o, 255 - v * 255 / 1000);
}

/* Iskra od ruba prema sredini: v = 0..1000 */
static void a_spark(void *p, int32_t v)
{
    spark_t *s = p;
    const float a = s->ang10 * (float)M_PI / 1800.0f;
    const float r = s->r0 + (6 - s->r0) * (v / 1000.0f);
    lv_obj_align(s->o, LV_ALIGN_CENTER, (int32_t)lroundf(r * sinf(a)), (int32_t)lroundf(-r * cosf(a)));
    fade(s->o, v < 150 ? v * 255 / 150 : 255 - (v - 150) * 255 / 850);
}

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

void ui_outro_start(lv_obj_t *scr)
{
    if (!s_sp) {
        s_sp = calloc(N_SPARK, sizeof(spark_t));
        s_ring = calloc(1, sizeof(ui_ring_t));
    }
    if (!s_sp || !s_ring) {
        return;
    }

    /* pocetak = zavrsetak paljenja */
    ui_ring_create(s_ring, scr, 72, 0, 360, UI_SEG_R_IN, UI_SEG_R_OUT, UI_SEG_W, 0.8f, true);
    ui_ring_set(s_ring, 1.0f);
    lv_obj_t *logo = ui_label(scr, &font_logo, UI_TEXT, "TT", 0, -14);
    lv_obj_set_style_text_letter_space(logo, -4, 0);
    lv_obj_t *audi = ui_label(scr, &font_txt_b, UI_TEXT, "AUDI", 0, -96);
    lv_obj_set_style_text_letter_space(audi, 12, 0);
    lv_obj_update_layout(audi);
    lv_obj_set_width(audi, lv_obj_get_width(audi));
    lv_obj_set_style_text_align(audi, LV_TEXT_ALIGN_LEFT, 0);

    /* 1) GOODBYE (crvenkasto) i podnaslov (0 - 900 ms) */
    lv_obj_t *bye = type_label(scr, &font_txt_b, UI_RED, BYE_TXT, 8, 72);
    anim(bye, a_bye, 0, (int32_t)strlen(BYE_TXT), 100, 560, NULL);
    lv_obj_t *sub = type_label(scr, &font_txt, UI_SUB, SUB_TXT, 4, 104);
    anim(sub, a_sub, 0, (int32_t)strlen(SUB_TXT), 520, 520, NULL);

    /* 2) rub se prazni unatrag, AUDI se brise (1100 - 2100 ms) */
    anim(s_ring, a_ring, 1000, 0, 1100, 950, lv_anim_path_ease_in_out);
    anim(audi, a_audi_out, 4, 0, 1150, 420, NULL);

    /* 3) tekst se gasi, TT odlazi (1700 - 2300 ms) */
    anim(bye, a_opa, 255, 0, 1750, 420, NULL);
    anim(sub, a_opa, 255, 0, 1700, 420, NULL);
    anim(logo, a_lift, 0, 1000, 1800, 480, lv_anim_path_ease_in);

    /* 4) iskre s ruba u sredinu (2050 - 2700 ms) */
    uint32_t seed = 4242;
    for (int i = 0; i < N_SPARK; i++) {
        seed = seed * 1103515245u + 12345u;
        s_sp[i].ang10 = (int16_t)(i * 3600 / N_SPARK + (int)((seed >> 16) % 120) - 60);
        s_sp[i].r0 = (int16_t)(170 + (int)((seed >> 8) % 50));
        const bool red = (i % 3) == 0;
        s_sp[i].o = dot(scr, (i % 4) == 0 ? 5 : 3, red ? UI_RED : (i % 2 ? UI_TEXT : UI_BLUE_LIGHT), 0);
        anim(&s_sp[i], a_spark, 0, 1000, 2050 + (seed >> 4) % 120, 520, lv_anim_path_ease_in);
    }

    /* 5) zadnja tocka svjetla u sredini se ugasi (2550 - 3200 ms) */
    lv_obj_t *halo = dot(scr, 30, UI_BLUE, 0);
    anim(halo, a_opa, 0, 90, 2550, 160, NULL);
    anim(halo, a_opa, 90, 0, 2760, 380, NULL);
    lv_obj_t *core = dot(scr, 10, UI_TEXT, 0);
    anim(core, a_opa, 0, 255, 2550, 120, NULL);
    anim(core, a_opa, 255, 0, 2720, 460, lv_anim_path_ease_in);
}
