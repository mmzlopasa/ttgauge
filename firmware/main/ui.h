#pragma once

#include "lvgl.h"

/* Trajanje boot ekrana prije prelaska na sat. */
#define UI_BOOT_MS     4300   /* trajanje animacije paljenja */
#define UI_FADE_MS     500

/* Boot slika (PNG 466x466): prvo ona poslana s mobitela, pa sa SD kartice, pa ugradena. */
#define UI_BOOT_DATA_VFS   "/data/boot.png"
#define UI_BOOT_DATA_LVGL  "S:/data/boot.png"
#define UI_BOOT_FILE_VFS   "/sdcard/boot.png"
#define UI_BOOT_FILE_LVGL  "S:/sdcard/boot.png"

/* true kad su svi ekrani izgradjeni (Bluetooth tek tada smije mijenjati zaslon) */
extern volatile bool g_ui_ready;

/* Pokrece boot ekran, gradi ekrane i prelazi na sat. Pozvati BEZ display locka (sam zakljucava). */
void ui_start(void);

/* Stvara ekran s analognim satom i vraca ga (jos nije prikazan). */
/* Animacija paljenja na boot ekranu; custom_img = boot slika s mobitela ili NULL */
void ui_intro_start(lv_obj_t *scr, const void *custom_img);
void ui_outro_start(lv_obj_t *scr);       /* odjava prije gasenja (~3.2 s) */
#define UI_OUTRO_MS 3400
void ui_ghost_save_now(void);

lv_obj_t *ui_clock_create(void);
lv_obj_t *ui_ghost_create(void);   /* maskota GHOST */
void ui_ghost_stats(uint32_t *pts, uint32_t *km, uint32_t *med);
void ui_perf_bests(uint32_t *a_ms, uint32_t *b_ms);
void ui_gforce_get(float *lat, float *lon);
lv_obj_t *ui_gps_create(void);     /* GPS brzina, kompas, sateliti */
lv_obj_t *ui_map_create(void);     /* karta s GPS polozajem (SD kartica) */
lv_obj_t *ui_dyno_create(void);    /* krivulja snage i momenta */
lv_obj_t *ui_toppulls_create(void);/* 10 najboljih poteza */
lv_obj_t *ui_exhaust_create(void); /* katalizator, AFR */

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

/* ID-evi ekrana (stalni, koristi ih i aplikacija na mobitelu) */
typedef enum {
    UI_PAGE_CLOCK = 0,
    UI_PAGE_ENGINE,
    UI_PAGE_TEMPS,
    UI_PAGE_INTAKE,
    UI_PAGE_DATA,
    UI_PAGE_FUEL,
    UI_PAGE_KNOCK,
    UI_PAGE_PERF,
    UI_PAGE_GFORCE,
    UI_PAGE_GHOST,
    UI_PAGE_GPS,
    UI_PAGE_MAP,
    UI_PAGE_DYNO,
    UI_PAGE_TOPPULLS,
    UI_PAGE_EXHAUST,
    UI_PAGE_COUNT
} ui_page_id_t;

/* Vlastiti ekrani iz aplikacije imaju ID 16..23 (utor 0..7) */
#define UI_CUSTOM_FIRST  16
#define UI_CUSTOM_MAX    8
#define UI_ID_MAX        (UI_CUSTOM_FIRST + UI_CUSTOM_MAX)

/* Povezuje ekrane (indeks = ID); u pocetku su svi vidljivi redom. */
void ui_nav_init(lv_obj_t *const *pages, int count);

/* Dodavanje / uklanjanje ekrana u radu (vlastiti ekrani). Pod display lockom. */
void ui_nav_register(int id, lv_obj_t *scr, bool show);
void ui_nav_unregister(int id);
lv_obj_t *ui_nav_page(int id);

/* Odmah prikazi ekran (bez animacije). Pod display lockom. */
void ui_nav_jump_id(int id);

/* Vidljivi ekrani redom (ostali su skriveni). Pod display lockom. */
void ui_nav_set_order(const uint8_t *ids, int n);
int ui_nav_get_order(uint8_t *ids);

/* Skok na ekran po ID-u (s animacijom). Pod display lockom. */
void ui_nav_goto_id(int id);
int ui_nav_current_id(void);
int ui_nav_first_id(void);

/* Brisanje najboljih vremena 0-100 / 100-200. Pod display lockom. */
void ui_perf_reset_best(void);

/* Sljedeci (+1) ili prethodni (-1) ekran, npr. za okretni gumb. */
void ui_nav_step(int delta);
