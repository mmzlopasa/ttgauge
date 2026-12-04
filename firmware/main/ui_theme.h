#pragma once

#include "lvgl.h"
#include "ui_fonts.h"
#include <stdbool.h>
#include <stdint.h>

/* Zajednicki izgled svih ekrana: R32 plava + crvena na crnoj (AMOLED). */

#define UI_CX 233
#define UI_CY 233

/* Boje i stil se mijenjaju iz aplikacije (Izgled); vrijede od sljedeceg paljenja. */
typedef struct {
    uint32_t accent;      /* glavni naglasak (R32 plava) */
    uint32_t light;       /* svjetliji naglasak */
    uint32_t ice;         /* pocetak skale */
    uint32_t deep;        /* tamni naglasak */
    uint32_t warn;        /* crvena zona, upozorenja */
    uint32_t text;        /* glavni tekst */
    uint8_t ring_style;   /* 0 = segmenti, 1 = puni luk */
    uint8_t seg_n;        /* broj segmenata na standardnom luku */
    uint8_t seg_w;        /* debljina segmenta */
    uint8_t glow;         /* sjaj ispod luka (0-255) */
} ui_theme_t;

extern ui_theme_t g_theme;

void theme_load(void);
void theme_save(void);
void theme_defaults(ui_theme_t *t);
uint32_t theme_dim(uint32_t col, uint8_t keep);   /* tamnija verzija boje (keep/255) */

#define UI_BLUE        (g_theme.accent)
#define UI_BLUE_LIGHT  (g_theme.light)
#define UI_ICE         (g_theme.ice)
#define UI_BLUE_DEEP   (g_theme.deep)
#define UI_BLUE_OFF    (theme_dim(g_theme.accent, 34))   /* ugaseni segmenti */
#define UI_RED         (g_theme.warn)
#define UI_RED_OFF     (theme_dim(g_theme.warn, 40))
#define UI_TEXT        (g_theme.text)
#define UI_SUB         0x8A93A6
#define UI_DIM         0x3A4357
#define UI_LINE        0x161D2E
#define UI_PANEL       0x0A0F1A
#define UI_PANEL_EDGE  0x243A66

/* Standardni luk: 270 stupnjeva, otvoren prema dolje */
#define UI_ARC_START   (-135.0f)
#define UI_ARC_SPAN    (270.0f)
#define UI_SEG_R_IN    188
#define UI_SEG_R_OUT   226
#define UI_SEG_W       (g_theme.seg_w)

/* Raspored po visini (pomak od sredine) */
#define UI_TITLE_Y     (-128)
#define UI_VALUE_Y     (-62)
#define UI_UNIT_Y      (6)

/* Segmentirani prsten: kratke radijalne crte po luku, vodeci segment svijetli,
 * ispod je mekani sjaj u boji naglaska. */
#define UI_RING_MAX_SEG 72

typedef struct {
    lv_obj_t *obj[UI_RING_MAX_SEG];
    lv_point_precise_t pts[UI_RING_MAX_SEG][2];
    int8_t state[UI_RING_MAX_SEG];
    int count;
    float red_from;          /* udio luka (0-1) od kojeg su segmenti crveni; >1 = nema crvenog */
    lv_obj_t *glow;          /* lv_arc ispod segmenata, moze biti NULL */
    bool glow_red;
} ui_ring_t;

/* start_deg: 0 = gore, smjer kazaljke na satu; span moze biti negativan. */
void ui_ring_create(ui_ring_t *r, lv_obj_t *parent, int count, float start_deg, float span_deg,
                    int32_t r_in, int32_t r_out, int32_t width, float red_from, bool glow);

/* Standardni luk (270 stupnjeva, 60 segmenata) sa sjajem. */
void ui_ring_std(ui_ring_t *r, lv_obj_t *parent, float red_from);

/* frac: 0-1, koliko luka je upaljeno. */
void ui_ring_set(ui_ring_t *r, float frac);

/* Kratka crta od r_in do r_out pod kutem deg (staticna oznaka skale). */
lv_obj_t *ui_tick(lv_obj_t *parent, lv_point_precise_t pts[2], float deg,
                  int32_t r_in, int32_t r_out, int32_t width, uint32_t color);

/* Pomice postojecu crtu na novi kut. */
void ui_tick_place(lv_obj_t *l, lv_point_precise_t pts[2], float deg,
                   int32_t r_in, int32_t r_out, int32_t width);

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color,
                   const char *txt, int32_t dx, int32_t dy);

/* Crni ekran s rubom (bezel). */
lv_obj_t *ui_screen(void);

/* Naslov na vrhu ekrana: plava ikona + tekst. Vraca label (za promjenu teksta/boje). */
lv_obj_t *ui_title(lv_obj_t *scr, const char *icon, const char *text);

/* Zaobljena "kapsula" s tekstom; vraca kapsulu, label je njezino prvo dijete. */
lv_obj_t *ui_chip(lv_obj_t *parent, int32_t dx, int32_t dy, int32_t w, int32_t h,
                  const lv_font_t *font, const char *text);
void ui_chip_style(lv_obj_t *chip, uint32_t text_color, uint32_t bg, lv_opa_t bg_opa, uint32_t border);
lv_obj_t *ui_chip_label(lv_obj_t *chip);

/* Podatak: vrijednost (font_num_m) i ispod ikona + naziv. Vraca label vrijednosti. */
lv_obj_t *ui_stat(lv_obj_t *parent, int32_t dx, int32_t dy, const char *icon, const char *name);

/* Tanka vodoravna crta. */
lv_obj_t *ui_hline(lv_obj_t *parent, int32_t dx, int32_t dy, int32_t w, uint32_t color);

/* Formatiranje decimalnog broja bez %f (lv_snprintf ne mora podrzavati float). */
void ui_fmt_fixed(char *buf, size_t n, float v, int decimals, bool plus_sign);
