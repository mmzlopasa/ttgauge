#pragma once

#include <stdbool.h>
#include <stdint.h>

#define OBD_MAX_DTC 16
#define OBD_MAX_VAG 24

typedef struct {
    char code[6];      /* npr. P0301 */
    bool pending;      /* mode 07: jos nije potvrdjena */
} obd_dtc_t;

typedef struct {
    uint8_t mod;       /* VAG adresa modula (01 motor, 02 mjenjac, 03 ABS ...) */
    uint16_t code;     /* VAG 5-znamenkasti kod kao u VCDS-u */
    uint8_t status;
} obd_vag_t;

typedef struct {
    bool connected;            /* motor odgovara na OBD upite */
    bool oil_from_coolant;     /* auto ne daje temp. ulja preko OBD-a: prikazuje se voda */
    uint32_t last_ok_ms;
    uint32_t frames;
    char status[40];
    bool dtc_valid;
    uint32_t dtc_read_ms;
    int dtc_n;
    obd_dtc_t dtc[OBD_MAX_DTC];
    volatile bool dtc_busy;    /* citanje/brisanje u tijeku */
    bool vag_valid;
    int vag_mods;              /* koliko modula se javilo */
    int vag_n;
    obd_vag_t vag[OBD_MAX_VAG];
} obd_state_t;

extern obd_state_t g_obd;

void obd_start(void);       /* nakon zaslona (CAN driver uzima malo interne RAM) */
void obd_dtc_read(void);    /* zatrazi citanje gresaka (mode 03 + 07) */
void obd_dtc_clear(void);   /* obrisi greske (mode 04) pa ih procitaj ponovo */
