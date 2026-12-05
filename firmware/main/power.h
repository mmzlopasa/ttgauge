#pragma once

/* Zvati rano u app_main (nakon NVS-a, prije Bluetootha i zaslona):
 * ako je ESP probudjen pokretom, provjeri kontakt i po potrebi odmah ponovo spava. */
void power_boot_check(void);

/* Zvati pod display lockom kad je UI spreman: prati gasenje auta (odjava + san). */
void power_start(void);
