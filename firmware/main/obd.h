#pragma once

#include <stdbool.h>
#include <stdint.h>

#define OBD_MAX_DTC 16

typedef struct {
    char code[6];      /* npr. P0301 */
    bool pending;      /* mode 07: jos nije potvrdjena */
} obd_dtc_t;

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
} obd_state_t;

extern obd_state_t g_obd;

void obd_start(void);       /* nakon zaslona (CAN driver uzima malo interne RAM) */
void obd_dtc_read(void);    /* zatrazi citanje gresaka (mode 03 + 07) */
void obd_dtc_clear(void);   /* obrisi greske (mode 04) pa ih procitaj ponovo */
