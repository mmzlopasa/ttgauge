#pragma once

#include "lvgl.h"

/* Vlastiti fontovi (Barlow Semi Condensed, OFL licenca) + ikone (Material Icons, Apache 2.0). */
LV_FONT_DECLARE(font_num_xl);   /* 124 px ExtraBold, brojke . - ° : */
LV_FONT_DECLARE(font_num_l);    /* 72 px Bold, brojke . - + % ° : i N */
LV_FONT_DECLARE(font_num_m);    /* 40 px Bold, sav ASCII + ° */
LV_FONT_DECLARE(font_txt);      /* 16 px tekst + ikone */
LV_FONT_DECLARE(font_txt_b);    /* 21 px podebljani tekst + ikone */
LV_FONT_DECLARE(font_logo);     /* 150 px kurziv, samo "T" (animacija paljenja) */

/* Ikone (UTF-8), rade u font_txt i font_txt_b */
#define IC_OIL      "\xEE\xB0\x95"  /* U+EC15 */
#define IC_TEMP     "\xEE\x87\xBF"  /* U+E1FF */
#define IC_WATER    "\xEE\x9E\x98"  /* U+E798 */
#define IC_BOLT     "\xEE\xA8\x8B"  /* U+EA0B */
#define IC_SPEED    "\xEE\xA7\xA4"  /* U+E9E4 */
#define IC_FLAG     "\xEE\x85\x93"  /* U+E153 */
#define IC_TROPHY   "\xEE\xA8\xA3"  /* U+EA23 */
#define IC_AIR      "\xEE\xBF\x98"  /* U+EFD8 */
#define IC_BATTERY  "\xEE\x86\xA4"  /* U+E1A4 */
#define IC_FIRE     "\xEE\xBD\x95"  /* U+EF55 */
#define IC_CHART    "\xEE\x9B\xA1"  /* U+E6E1 */
#define IC_TIMER    "\xEE\x90\xA5"  /* U+E425 */
#define IC_UP       "\xEE\x97\x98"  /* U+E5D8 */
#define IC_CAR      "\xEE\x94\xB1"  /* U+E531 */
#define IC_TARGET   "\xEE\x95\x9C"  /* U+E55C */
#define IC_FUEL     "\xEE\x95\x86"  /* U+E546 */
#define IC_EQ       "\xEE\x80\x9D"  /* U+E01D */
#define IC_PRESS    "\xEE\xA5\x8D"  /* U+E94D */
#define IC_TUNE     "\xEE\x90\xA9"  /* U+E429 */
#define IC_WAVES    "\xEE\x85\xB6"  /* U+E176 */
#define IC_SWAP     "\xEE\xA3\x94"  /* U+E8D4 */
#define IC_SWAP_V   "\xEE\xA3\x95"  /* U+E8D5 */
#define IC_SAT      "\xEE\xAC\xBA"  /* U+EB3A */
#define IC_NAV      "\xEE\x95\x9D"  /* U+E55D */
#define IC_GPS      "\xEE\x86\xB3"  /* U+E1B3 */
#define IC_PLACE    "\xEE\x95\xA9"  /* U+E569 */
