#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Zajednicki podaci o vozilu. Sada ih puni demo generator,
 * kasnije ce ih puniti CAN/OBD modul, a ekrani samo citaju odavde. */

#define VDATA_CYL 6

typedef struct {
    float rpm;
    float speed_kmh;
    int gear;               /* 0 = N, 1-6 */
    float intake_c;         /* temperatura usisa */
    float coolant_c;        /* voda */
    float oil_c;            /* ulje (VAG protokol) */
    float map_kpa;          /* apsolutni tlak usisne grane */
    float baro_kpa;         /* atmosferski tlak */
    float load_pct;         /* opterecenje motora */
    float throttle_pct;     /* zaklopka */
    float pedal_pct;        /* papucica gasa */
    float ign_deg;          /* pretpaljenje, stupnjevi prije GMT */
    float maf_gs;           /* protok zraka g/s */
    float battery_v;
    float lambda;           /* 1.00 = stehiometrijski */
    float lambda_target;
    float stft_pct;         /* kratkorocna korekcija goriva */
    float ltft_pct;         /* dugorocna korekcija goriva */
    float knock_deg[VDATA_CYL]; /* povucen kut paljenja po cilindru (0 ili negativno) */
    float torque_nm;        /* procjena */
    float cat_c;            /* temperatura katalizatora (OBD PID 0x3C) */
    bool demo;              /* true dok podaci dolaze iz demo generatora */
} vdata_t;

extern vdata_t g_vdata;

/* Audi TT 8J 3.2 V6 (BUB) */
#define VDATA_RPM_MAX   7000
#define VDATA_RPM_RED   6500

/* Pomak demo simulacije za dt_ms milisekundi. */
void vdata_demo_update(uint32_t dt_ms);
