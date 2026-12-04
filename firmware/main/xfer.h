#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Prijenos velikih datoteka preko Bluetootha (bez WiFi-ja):
 *   CMD "xfer:fw:<velicina>"   - novi firmware (OTA)
 *   CMD "xfer:boot:<velicina>" - boot slika PNG u /data/boot.png
 *   XFER pisanja: [4 B pomak, little endian][podaci]
 *   CMD "xfer:end"             - provjera i zavrsetak (firmware: ponovno pokretanje)
 *   CMD "xfer:abort"           - prekid
 *   CMD "boot:del"             - brise vlastitu boot sliku
 *   citanje XFER: {"st":"idle|rx|ok|err","off":N,"size":N,"err":"..."} */

bool xfer_cmd(const char *s);                 /* true ako je naredba prepoznata */
void xfer_data(const uint8_t *d, size_t n);
char *xfer_status_json(void);                 /* malloc, oslobodi s free/cJSON_free */
bool xfer_active(void);

/* Nadogradnja sa SD kartice: /sdcard/update.bin (ili ttgauge-firmware.bin).
 * Poziva se pri paljenju nakon zaslona; ako datoteka postoji, flasha je,
 * preimenuje u .done i ponovno pokrece. */
void xfer_sd_update(void);
