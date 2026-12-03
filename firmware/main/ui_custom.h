#pragma once

#include <stdbool.h>
#include "ui.h"

/* Vlastiti ekrani koje korisnik slaze u aplikaciji (do UI_CUSTOM_MAX).
 * Opis ekrana je JSON (vidi docs/PROTOCOL.md, "Vlastiti ekrani"):
 *   {"t":"Naslov","ic":3,"tp":"gauge","w":[{"s":"rpm","l":"RPM","mn":0,"mx":7000,"wr":6500,"d":0}, ...]}
 * Predlosci (tp): gauge, number, quad, bars. */

/* Ucita spremljene ekrane iz NVS-a i napravi ih (pod display lockom). */
void ui_custom_load_all(void);

/* Postavi / zamijeni ekran u utoru iz JSON-a; spremi u NVS. Pod display lockom. */
bool ui_custom_set(int slot, const char *json, bool show);

/* Obrisi ekran u utoru. Pod display lockom. */
void ui_custom_delete(int slot);

/* JSON ekrana u utoru (malloc, osloboditi s free) ili NULL ako je prazan. */
char *ui_custom_get_json(int slot);

/* Naslov ekrana u utoru ili NULL. */
const char *ui_custom_title(int slot);
