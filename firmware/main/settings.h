#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"

/* Postavke koje mijenja aplikacija na mobitelu (spremaju se u NVS). */
typedef struct {
    uint8_t order[UI_ID_MAX];       /* vidljivi ekrani redom (ID-evi) */
    uint8_t order_n;
    bool demo;                      /* demo voznja dok nema podataka iz auta */
    uint16_t shift_rpm;             /* SHIFT svjetlo (toplo) */
    uint16_t shift_cold;            /* SHIFT svjetlo dok je ulje hladno */
    uint8_t cold_oil;               /* ispod ove temperature ulja motor je "hladan" */
    int16_t rot_x10;                /* korekcija rotacije od tvornicke (desetinke stupnja, -300..300) */
    bool auto_off;                  /* ugasi se kad auto ugasi kontakt (stalno napajanje) */
    uint8_t off_delay_s;            /* koliko sekundi nakon gasenja auta */
} settings_t;

extern settings_t g_settings;

/* Tvornicka rotacija slike za ugradnju u TT (zaslon u ventilaciji stoji -4 st.).
 * U aplikaciji se to prikazuje kao 0; stvarni kut = ROT_BASE_X10 + rot_x10. */
#define ROT_BASE_X10 (-40)
#define ROT_ACTUAL_X10() (ROT_BASE_X10 + g_settings.rot_x10)

void settings_load(void);
void settings_save(void);

/* Kratki nazivi ekrana po ID-u (za aplikaciju). */
extern const char *const g_page_names[UI_PAGE_COUNT];
