#pragma once

#include <stdbool.h>
#include <stdint.h>

/* GPS (LC76G na -G verziji plocice, preko I2C). */
typedef struct {
    bool present;       /* modul odgovara */
    bool fix;           /* ima polozaj */
    double lat, lon;    /* stupnjevi */
    float speed_kmh;
    float course;       /* smjer kretanja, 0 = sjever, stupnjevi */
    int sats;
    uint32_t updated_ms;
} gps_t;

extern volatile gps_t g_gps;

void gps_start(void);
