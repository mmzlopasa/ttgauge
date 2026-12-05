#pragma once

/* Bluetooth Low Energy veza s aplikacijom na mobitelu (NimBLE).
 * Usluga 7a1f0001-5c3e-4b8a-9d2f-1e6b3c8a9000, karakteristike:
 *   7a1f0002 LIVE   (read, notify)  binarni paket podataka, 10 x u sekundi
 *   7a1f0003 CONFIG (read, write)   JSON: day, night, demo, order
 *   7a1f0004 CMD    (write)         tekst: wifi:on, wifi:off, page:N, best:reset, reboot
 *   7a1f0005 INFO   (read)          JSON: verzija, nazivi ekrana, WiFi podaci
 * Opis paketa je u docs/PROTOCOL.md u repou. */

#include <stdbool.h>

void ble_start(void);
bool ble_connected(void);   /* mobitel je spojen */
