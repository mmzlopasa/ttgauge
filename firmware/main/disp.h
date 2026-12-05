#pragma once

#include "esp_err.h"
#include "lvgl.h"

/* Vlastito pokretanje ekrana (umjesto bsp_display_start):
 *  - ekran se pali tek kad je memorija ekrana obrisana u crno i svjetlina je 0
 *    (nema bijelog bljeska pri paljenju),
 *  - LVGL medjuspremnici su u brzoj internoj memoriji (DMA), bez kopiranja.
 * Zakljucavanje ostaje bsp_display_lock()/bsp_display_unlock(). */
lv_display_t *disp_start(void);

/* Svjetlina 0-100 %. Pozivati iz LVGL konteksta (pod lockom). */
esp_err_t disp_brightness_set(int percent);

/* Softverska rotacija slike i dodira (desetinke stupnja, 0 = iskljuceno). Pod lockom. */
void disp_set_rotation(int rot_x10);

/* Ugasi zaslon (svjetlina 0, display off, sleep) prije dubokog sna. */
esp_err_t disp_power_off(void);
