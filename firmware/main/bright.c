#include "bright.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_log.h"
#include "nvs.h"
#include "lvgl.h"
#include "ui_fonts.h"
#include "disp.h"

static const char *TAG = "bright";

/* Zagreb */
#define SUN_LAT       45.815f
#define SUN_LON       15.982f
#define RAMP_MIN      40.0f      /* prijelaz dan/noc traje 40 min, sredina je izlazak/zalazak */

#define DEF_DAY       60
#define DEF_NIGHT     15
#define LVL_MIN       5
#define LVL_MAX       100

#define NVS_NS        "disp"
#define NVS_DAY       "day"
#define NVS_NIGHT     "night"

#define AUTO_MS       1000
#define HIDE_MS       4000

#define COLOR_PANEL   0x101010
#define COLOR_BORDER  0x2A2A2A
#define COLOR_TEXT    0xF2F2F2
#define COLOR_SUB     0x8C8C8C
#define COLOR_ACCENT  0x2E7BFF

static uint8_t s_day = DEF_DAY;
static uint8_t s_night = DEF_NIGHT;
static int s_applied = -1;

static float s_sunrise_utc;     /* minute od ponoci UTC */
static float s_sunset_utc;
static int s_sun_yday = -1;

static lv_obj_t *s_panel;
static lv_obj_t *s_title;
static lv_obj_t *s_sun_lbl;
static lv_obj_t *s_slider;
static uint32_t s_shown_at;

/* ---------- Sunce (NOAA priblizne formule, tocnost oko 1-2 min) ---------- */

static float deg2rad(float d) { return d * 0.017453293f; }
static float rad2deg(float r) { return r * 57.29578f; }

static void sun_compute(const struct tm *g)
{
    const float gam = 2.0f * 3.14159265f / 365.0f * (float)g->tm_yday;
    const float eqtime = 229.18f * (0.000075f + 0.001868f * cosf(gam) - 0.032077f * sinf(gam)
                                    - 0.014615f * cosf(2 * gam) - 0.040849f * sinf(2 * gam));
    const float decl = 0.006918f - 0.399912f * cosf(gam) + 0.070257f * sinf(gam)
                       - 0.006758f * cosf(2 * gam) + 0.000907f * sinf(2 * gam)
                       - 0.002697f * cosf(3 * gam) + 0.00148f * sinf(3 * gam);
    const float lat = deg2rad(SUN_LAT);
    float c = cosf(deg2rad(90.833f)) / (cosf(lat) * cosf(decl)) - tanf(lat) * tanf(decl);
    if (c > 1.0f) {
        c = 1.0f;
    } else if (c < -1.0f) {
        c = -1.0f;
    }
    const float ha = rad2deg(acosf(c));
    s_sunrise_utc = 720.0f - 4.0f * (SUN_LON + ha) - eqtime;
    s_sunset_utc  = 720.0f - 4.0f * (SUN_LON - ha) - eqtime;
    s_sun_yday = g->tm_yday;
}

static float clamp01(float x)
{
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

/* 1.0 = puni dan, 0.0 = noc, izmedu = prijelaz. */
static float day_factor(void)
{
    const time_t now = time(NULL);
    struct tm g;
    gmtime_r(&now, &g);
    if (g.tm_year + 1900 < 2025) {
        return 1.0f; /* vrijeme nije postavljeno, uzmi dan */
    }
    if (g.tm_yday != s_sun_yday) {
        sun_compute(&g);
    }
    const float t = g.tm_hour * 60.0f + g.tm_min + g.tm_sec / 60.0f;
    const float morning = clamp01((t - s_sunrise_utc + RAMP_MIN / 2) / RAMP_MIN);
    const float evening = clamp01((s_sunset_utc + RAMP_MIN / 2 - t) / RAMP_MIN);
    return morning < evening ? morning : evening;
}

static int level_now(float f)
{
    return (int)lroundf(s_night + (s_day - s_night) * f);
}

static void apply(int lvl)
{
    if (lvl < LVL_MIN) {
        lvl = LVL_MIN;
    } else if (lvl > LVL_MAX) {
        lvl = LVL_MAX;
    }
    if (lvl != s_applied) {
        s_applied = lvl;
        disp_brightness_set(lvl);
    }
}

/* ---------- NVS ---------- */

static void settings_load(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        uint8_t v;
        if (nvs_get_u8(h, NVS_DAY, &v) == ESP_OK && v >= LVL_MIN && v <= LVL_MAX) {
            s_day = v;
        }
        if (nvs_get_u8(h, NVS_NIGHT, &v) == ESP_OK && v >= LVL_MIN && v <= LVL_MAX) {
            s_night = v;
        }
        nvs_close(h);
    }
}

static void settings_save(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, NVS_DAY, s_day);
        nvs_set_u8(h, NVS_NIGHT, s_night);
        nvs_commit(h);
        nvs_close(h);
    }
}

void bright_init(void)
{
    settings_load();
    const float f = day_factor();
    apply(level_now(f));
    ESP_LOGI(TAG, "Svjetlina %d %% (dan %u, noc %u)", s_applied, s_day, s_night);
}

/* ---------- Klizac ---------- */

static void minutes_to_local(float utc_min, char *buf, size_t n)
{
    const time_t now = time(NULL);
    /* ponoc UTC danasnjeg dana (time_t je u UTC sekundama) */
    const time_t midnight_utc = now - ((time_t)(now % 86400));
    const time_t t = midnight_utc + (time_t)lroundf(utc_min * 60.0f);
    struct tm lt;
    localtime_r(&t, &lt);
    lv_snprintf(buf, n, "%02d:%02d", lt.tm_hour, lt.tm_min);
}

static void panel_refresh(void)
{
    const bool is_day = day_factor() >= 0.5f;
    lv_label_set_text_fmt(s_title, "%s  %d%%", is_day ? "DAY" : "NIGHT",
                          is_day ? s_day : s_night);
    lv_slider_set_value(s_slider, is_day ? s_day : s_night, LV_ANIM_OFF);

    char rise[8], set[8];
    minutes_to_local(s_sunrise_utc, rise, sizeof(rise));
    minutes_to_local(s_sunset_utc, set, sizeof(set));
    lv_label_set_text_fmt(s_sun_lbl, "AUTO   SUN %s - %s", rise, set);
}

static void slider_cb(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    s_shown_at = lv_tick_get();
    if (code == LV_EVENT_VALUE_CHANGED) {
        const int v = lv_slider_get_value(s_slider);
        const float f = day_factor();
        if (f >= 0.5f) {
            s_day = (uint8_t)v;
        } else {
            s_night = (uint8_t)v;
        }
        lv_label_set_text_fmt(s_title, "%s  %d%%", f >= 0.5f ? "DAY" : "NIGHT", v);
        apply(level_now(f));
    } else if (code == LV_EVENT_RELEASED) {
        settings_save();
        ESP_LOGI(TAG, "Spremljeno: dan %u, noc %u", s_day, s_night);
    }
}

static void auto_cb(lv_timer_t *t)
{
    (void)t;
    apply(level_now(day_factor()));
    if (!lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN) &&
        !lv_obj_has_state(s_slider, LV_STATE_PRESSED) &&
        lv_tick_elaps(s_shown_at) > HIDE_MS) {
        lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

void ui_bright_show(void)
{
    s_shown_at = lv_tick_get();
    panel_refresh();
    lv_obj_remove_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
}

void ui_bright_create(void)
{
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, 320, 170);
    lv_obj_center(s_panel);
    lv_obj_set_style_radius(s_panel, 36, 0);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_panel, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_border_width(s_panel, 2, 0);
    lv_obj_remove_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);

    s_title = lv_label_create(s_panel);
    lv_obj_set_style_text_font(s_title, &font_num_m, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 22);

    s_slider = lv_slider_create(s_panel);
    lv_obj_set_size(s_slider, 250, 14);
    lv_obj_align(s_slider, LV_ALIGN_CENTER, 0, 8);
    lv_slider_set_range(s_slider, LVL_MIN, LVL_MAX);
    lv_obj_set_ext_click_area(s_slider, 24);
    lv_obj_set_style_bg_color(s_slider, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_slider, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_slider, lv_color_hex(COLOR_TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s_slider, 8, LV_PART_KNOB);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_PRESSED, NULL);

    s_sun_lbl = lv_label_create(s_panel);
    lv_obj_set_style_text_font(s_sun_lbl, &font_txt, 0);
    lv_obj_set_style_text_color(s_sun_lbl, lv_color_hex(COLOR_SUB), 0);
    lv_obj_align(s_sun_lbl, LV_ALIGN_BOTTOM_MID, 0, -24);

    lv_timer_create(auto_cb, AUTO_MS, NULL);
}

/* ---------- Za aplikaciju na mobitelu ---------- */

void bright_get(int *day, int *night, int *now)
{
    if (day) {
        *day = s_day;
    }
    if (night) {
        *night = s_night;
    }
    if (now) {
        *now = s_applied;
    }
}

void bright_set(int day, int night)
{
    if (day >= LVL_MIN && day <= LVL_MAX) {
        s_day = (uint8_t)day;
    }
    if (night >= LVL_MIN && night <= LVL_MAX) {
        s_night = (uint8_t)night;
    }
    settings_save();
    apply(level_now(day_factor()));
}
