#pragma once

#include <stdbool.h>
#include "esp_err.h"

/* WiFi pristupna tocka na zahtjev (ukljucuje je aplikacija preko Bluetootha).
 * Mobitel se spoji na nju i salje boot sliku ili novi firmware:
 *   GET  /info  -> JSON s verzijom
 *   POST /boot  -> PNG 466x466 (sprema u /data/boot.png)
 *   DELETE /boot -> brise vlastitu boot sliku
 *   POST /ota   -> firmware .bin, nakon uspjeha ponovno pokretanje */

#define WIFI_AP_IP "192.168.4.1"

esp_err_t wifi_srv_start(void);
void wifi_srv_stop(void);
bool wifi_srv_is_on(void);

/* Naziv mreze i lozinka (stalni za ovu plocicu). */
const char *wifi_srv_ssid(void);
const char *wifi_srv_pass(void);

/* true dok traje primanje firmwarea */
bool wifi_srv_ota_busy(void);

/* Zadnja greska pri paljenju WiFi-ja ("" ako je sve u redu) */
const char *wifi_srv_err(void);
