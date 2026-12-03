#pragma once

#include "lvgl.h"

/* Trajanje boot ekrana prije prelaska na sat. */
#define UI_BOOT_MS     2500
#define UI_FADE_MS     500

/* Ako postoji na SD kartici, ova slika ima prednost pred ugradenom (PNG 466x466). */
#define UI_BOOT_FILE_VFS   "/sdcard/boot.png"
#define UI_BOOT_FILE_LVGL  "S:/sdcard/boot.png"

/* Pokrece boot ekran, gradi ekrane i prelazi na sat. Pozvati BEZ display locka (sam zakljucava). */
void ui_start(void);

/* Stvara ekran s analognim satom i vraca ga (jos nije prikazan). */
lv_obj_t *ui_clock_create(void);

/* Stvara ekran mjeraca okretaja (za sada s demo podacima). */
lv_obj_t *ui_gauge_create(void);

/* Ekran 0-100 / 100-200 km/h s najboljim vremenima. */
lv_obj_t *ui_perf_create(void);

/* G-metar (senzor pokreta na plocici). */
lv_obj_t *ui_gforce_create(void);

/* Temperature ulja i vode. */
lv_obj_t *ui_temps_create(void);

/* Usisna grana: podtlak, opterecenje, zaklopka. */
lv_obj_t *ui_intake_create(void);

/* Moment, snaga, paljenje, zrak, papucica, napon. */
lv_obj_t *ui_edata_create(void);

/* Lambda s grafom i korekcije goriva. */
lv_obj_t *ui_fuel_create(void);

/* Povuceno paljenje po cilindru (6 cilindara). */
lv_obj_t *ui_cyl_create(void);

/* Povezuje ekrane redom za povlacenje lijevo/desno; prvi je pocetni. */
void ui_nav_init(lv_obj_t *const *pages, int count);

/* Sljedeci (+1) ili prethodni (-1) ekran, npr. za okretni gumb. */
void ui_nav_step(int delta);
