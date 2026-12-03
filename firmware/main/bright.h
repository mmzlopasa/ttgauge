#pragma once

/* Svjetlina ekrana: dnevna i nocna razina, automatski prelazak
 * prema izlasku i zalasku sunca (Zagreb), postavke u NVS-u. */

/* Ucita postavke i odmah postavi svjetlinu. Pozvati nakon time_init(). */
void bright_init(void);

/* Stvara klizac svjetline (skriven) i timer za automatiku. Pod display lockom. */
void ui_bright_create(void);

/* Prikazuje klizac (povlacenje prstom prema dolje). */
void ui_bright_show(void);

/* Trenutne postavke (dan, noc u %) i trenutna svjetlina; bilo koji pokazivac moze biti NULL. */
void bright_get(int *day, int *night, int *now);

/* Nove razine (5-100 %), spremi i odmah primijeni. Pod display lockom. */
void bright_set(int day, int night);
