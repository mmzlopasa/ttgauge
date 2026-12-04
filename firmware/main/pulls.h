#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Potezi pod punim gasom u jednoj brzini: iz njih se rade DYNO krivulja i TOP PULLS.
 * Snaga se racuna iz momenta motora i okretaja (procjena ECU-a, ne valjci). */

#define PULL_BINS    71      /* 0-7000 o/min u koracima od 100 */
#define PULL_TOP     10

typedef struct {
    uint16_t ks[PULL_BINS];  /* snaga po okretajima (KS), 0 = nema podatka */
    uint16_t nm[PULL_BINS];  /* moment (Nm) */
} pull_curve_t;

typedef struct {
    uint16_t pk_ks, pk_ks_rpm;
    uint16_t pk_nm, pk_nm_rpm;
    uint16_t rpm0, rpm1;
    uint16_t spd0, spd1;
    int8_t gear;
    int8_t knock10;          /* najvise povuceno paljenje x10 (npr. -23 = -2.3 stupnja) */
    uint32_t when;           /* redni broj poteza */
} pull_t;

typedef struct {
    pull_t top[PULL_TOP];    /* sortirano po snazi, prazno: pk_ks = 0 */
    pull_curve_t best;       /* krivulja najjaceg poteza */
    pull_t best_info;
    pull_curve_t last;       /* zadnji potez */
    pull_t last_info;
    bool active;             /* potez upravo traje */
    pull_curve_t live;
    pull_t live_info;
    uint32_t changes;        /* povecava se kad se nesto promijeni (za osvjezavanje ekrana) */
} pulls_t;

extern pulls_t g_pulls;

void pulls_init(void);              /* ucita iz NVS-a */
void pulls_step(uint32_t dt_ms);    /* zvati redovito (npr. svakih 50 ms) */
void pulls_reset(void);
