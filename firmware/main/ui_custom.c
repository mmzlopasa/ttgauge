#include "ui_custom.h"
#include "ui_theme.h"
#include "vdata.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "custom";

#define NVS_NS     "scr"
#define MAX_W      4
#define UPDATE_MS  100

typedef enum { TPL_GAUGE = 0, TPL_NUMBER, TPL_QUAD, TPL_BARS } tpl_t;

typedef struct {
    char src[10];
    char label[18];
    float mn, mx, wr;
    uint8_t dec;
} cw_t;

typedef struct {
    bool used;
    char title[22];
    uint8_t icon;
    tpl_t tpl;
    cw_t w[MAX_W];
    int nw;
    /* LVGL */
    lv_obj_t *scr;
    lv_timer_t *timer;
    ui_ring_t ring;
    lv_obj_t *val[MAX_W];
    lv_obj_t *bar[MAX_W];
    int red[MAX_W];
} cscreen_t;

static cscreen_t s_cs[UI_CUSTOM_MAX];

/* ---------- Izvori podataka ---------- */

typedef struct {
    const char *key;
    const char *unit;
    const char *icon;
    const char *name;
} src_t;

static const src_t SRC[] = {
    {"rpm", "RPM", IC_CAR, "RPM"},
    {"speed", "KM/H", IC_SPEED, "KM/H"},
    {"gear", "", IC_SWAP, "GEAR"},
    {"water", "\xC2\xB0" "C", IC_WATER, "WATER"},
    {"oil", "\xC2\xB0" "C", IC_OIL, "OIL"},
    {"intake", "\xC2\xB0" "C", IC_AIR, "INTAKE"},
    {"map", "KPA", IC_PRESS, "MAP"},
    {"vac", "BAR", IC_PRESS, "VACUUM"},
    {"load", "%", IC_CAR, "LOAD"},
    {"thr", "%", IC_TUNE, "THROTTLE"},
    {"pedal", "%", IC_SPEED, "PEDAL"},
    {"ign", "\xC2\xB0", IC_BOLT, "IGNITION"},
    {"maf", "G/S", IC_AIR, "AIR"},
    {"batt", "V", IC_BATTERY, "BATTERY"},
    {"lambda", "", IC_WAVES, "LAMBDA"},
    {"afr", "", IC_WAVES, "AFR"},
    {"stft", "%", IC_FUEL, "STFT"},
    {"ltft", "%", IC_FUEL, "LTFT"},
    {"torque", "NM", IC_EQ, "TORQUE"},
    {"power", "KS", IC_FIRE, "POWER"},
};

static const char *const ICONS[] = {
    IC_CAR, IC_TEMP, IC_OIL, IC_WATER, IC_BOLT, IC_SPEED, IC_FLAG, IC_TROPHY, IC_AIR, IC_BATTERY,
    IC_FIRE, IC_CHART, IC_TIMER, IC_TARGET, IC_FUEL, IC_EQ, IC_PRESS, IC_TUNE, IC_WAVES,
};
#define ICON_N ((int)(sizeof(ICONS) / sizeof(ICONS[0])))

static const src_t *src_find(const char *k)
{
    for (size_t i = 0; i < sizeof(SRC) / sizeof(SRC[0]); i++) {
        if (strcmp(SRC[i].key, k) == 0) {
            return &SRC[i];
        }
    }
    return &SRC[0];
}

static float src_value(const char *k)
{
    const vdata_t *v = &g_vdata;
    if (!strcmp(k, "rpm")) return v->rpm;
    if (!strcmp(k, "speed")) return v->speed_kmh;
    if (!strcmp(k, "gear")) return (float)v->gear;
    if (!strcmp(k, "water")) return v->coolant_c;
    if (!strcmp(k, "oil")) return v->oil_c;
    if (!strcmp(k, "intake")) return v->intake_c;
    if (!strcmp(k, "map")) return v->map_kpa;
    if (!strcmp(k, "vac")) return (v->map_kpa - v->baro_kpa) / 100.0f;
    if (!strcmp(k, "load")) return v->load_pct;
    if (!strcmp(k, "thr")) return v->throttle_pct;
    if (!strcmp(k, "pedal")) return v->pedal_pct;
    if (!strcmp(k, "ign")) return v->ign_deg;
    if (!strcmp(k, "maf")) return v->maf_gs;
    if (!strcmp(k, "batt")) return v->battery_v;
    if (!strcmp(k, "lambda")) return v->lambda;
    if (!strcmp(k, "afr")) return v->lambda * 14.7f;
    if (!strcmp(k, "stft")) return v->stft_pct;
    if (!strcmp(k, "ltft")) return v->ltft_pct;
    if (!strcmp(k, "torque")) return v->torque_nm > 0 ? v->torque_nm : 0;
    if (!strcmp(k, "power")) return (v->torque_nm > 0 ? v->torque_nm : 0) * v->rpm / 7023.5f;
    return 0;
}

static void fmt_val(const cw_t *w, char *buf, size_t n)
{
    const float v = src_value(w->src);
    if (!strcmp(w->src, "gear")) {
        if ((int)v <= 0) {
            snprintf(buf, n, "N");
        } else {
            snprintf(buf, n, "%d", (int)v);
        }
        return;
    }
    ui_fmt_fixed(buf, n, v, w->dec > 3 ? 3 : w->dec, false);
}

/* ---------- JSON ---------- */

static tpl_t tpl_from(const char *s)
{
    if (s && !strcmp(s, "number")) return TPL_NUMBER;
    if (s && !strcmp(s, "quad")) return TPL_QUAD;
    if (s && !strcmp(s, "bars")) return TPL_BARS;
    return TPL_GAUGE;
}

static const char *tpl_name(tpl_t t)
{
    static const char *const n[] = {"gauge", "number", "quad", "bars"};
    return n[t];
}

static int tpl_widgets(tpl_t t)
{
    return t == TPL_QUAD ? 4 : 3;
}

static float num_or(const cJSON *o, const char *k, float def)
{
    const cJSON *it = cJSON_GetObjectItem(o, k);
    return cJSON_IsNumber(it) ? (float)it->valuedouble : def;
}

static bool def_parse(cscreen_t *c, const char *json)
{
    cJSON *o = cJSON_Parse(json);
    if (!o) {
        return false;
    }
    memset(c->w, 0, sizeof(c->w));
    const cJSON *t = cJSON_GetObjectItem(o, "t");
    snprintf(c->title, sizeof(c->title), "%s", cJSON_IsString(t) ? t->valuestring : "CUSTOM");
    int ic = (int)num_or(o, "ic", 0);
    c->icon = (uint8_t)(ic >= 0 && ic < ICON_N ? ic : 0);
    const cJSON *tp = cJSON_GetObjectItem(o, "tp");
    c->tpl = tpl_from(cJSON_IsString(tp) ? tp->valuestring : NULL);
    c->nw = 0;
    const cJSON *arr = cJSON_GetObjectItem(o, "w");
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
        if (c->nw >= MAX_W) {
            break;
        }
        cw_t *w = &c->w[c->nw++];
        const cJSON *s = cJSON_GetObjectItem(it, "s");
        snprintf(w->src, sizeof(w->src), "%s", cJSON_IsString(s) ? s->valuestring : "rpm");
        const cJSON *l = cJSON_GetObjectItem(it, "l");
        snprintf(w->label, sizeof(w->label), "%s", cJSON_IsString(l) ? l->valuestring : "");
        w->mn = num_or(it, "mn", 0);
        w->mx = num_or(it, "mx", 100);
        w->wr = num_or(it, "wr", 0);
        w->dec = (uint8_t)num_or(it, "d", 0);
        if (w->mx <= w->mn) {
            w->mx = w->mn + 1;
        }
    }
    cJSON_Delete(o);
    const int need = tpl_widgets(c->tpl);
    while (c->nw < need) {
        cw_t *w = &c->w[c->nw++];
        snprintf(w->src, sizeof(w->src), "%s", "speed");
        w->mx = 250;
    }
    return true;
}

static char *def_json(const cscreen_t *c)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "t", c->title);
    cJSON_AddNumberToObject(o, "ic", c->icon);
    cJSON_AddStringToObject(o, "tp", tpl_name(c->tpl));
    cJSON *arr = cJSON_AddArrayToObject(o, "w");
    for (int i = 0; i < c->nw; i++) {
        const cw_t *w = &c->w[i];
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "s", w->src);
        cJSON_AddStringToObject(x, "l", w->label);
        cJSON_AddNumberToObject(x, "mn", w->mn);
        cJSON_AddNumberToObject(x, "mx", w->mx);
        cJSON_AddNumberToObject(x, "wr", w->wr);
        cJSON_AddNumberToObject(x, "d", w->dec);
        cJSON_AddItemToArray(arr, x);
    }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

/* ---------- Iscrtavanje ---------- */

static const char *label_of(const cw_t *w)
{
    if (w->label[0]) {
        return w->label;
    }
    static char buf[UI_CUSTOM_MAX * MAX_W][24];
    static int next;
    const src_t *s = src_find(w->src);
    char *b = buf[next++ % (UI_CUSTOM_MAX * MAX_W)];
    if (s->unit[0] && strcmp(s->unit, s->name) != 0) {
        snprintf(b, 24, "%s %s", s->name, s->unit);
    } else {
        snprintf(b, 24, "%s", s->name);
    }
    return b;
}

static bool warn_of(const cw_t *w, float v)
{
    return w->wr > w->mn && v >= w->wr;
}

static void update_cb(lv_timer_t *t)
{
    cscreen_t *c = lv_timer_get_user_data(t);
    char b[16];
    for (int i = 0; i < c->nw; i++) {
        const cw_t *w = &c->w[i];
        const float v = src_value(w->src);
        if (c->val[i]) {
            fmt_val(w, b, sizeof(b));
            lv_label_set_text(c->val[i], b);
            const int red = warn_of(w, v);
            if (red != c->red[i]) {
                c->red[i] = red;
                lv_obj_set_style_text_color(c->val[i], lv_color_hex(red ? UI_RED : UI_TEXT), 0);
            }
        }
        if (c->bar[i]) {
            float f = (v - w->mn) / (w->mx - w->mn);
            f = f < 0 ? 0 : (f > 1 ? 1 : f);
            lv_obj_set_width(c->bar[i], 4 + (int32_t)lroundf(f * 236));
            lv_obj_set_style_bg_color(c->bar[i], lv_color_hex(warn_of(w, v) ? UI_RED : UI_BLUE), 0);
        }
    }
    if (c->tpl == TPL_GAUGE) {
        const cw_t *w = &c->w[0];
        ui_ring_set(&c->ring, (src_value(w->src) - w->mn) / (w->mx - w->mn));
    }
}

static lv_obj_t *bar_row(lv_obj_t *scr, const cw_t *w, int32_t y, lv_obj_t **val_out)
{
    lv_obj_t *n = ui_label(scr, &font_txt_b, UI_SUB, "", 0, 0);
    lv_label_set_text_fmt(n, "%s  %s", src_find(w->src)->icon, label_of(w));
    lv_obj_set_style_text_letter_space(n, 1, 0);
    lv_obj_set_width(n, 160);
    lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(n, LV_ALIGN_CENTER, -40, y - 20);
    *val_out = ui_label(scr, &font_num_m, UI_TEXT, "--", 0, 0);
    lv_obj_set_width(*val_out, 90);
    lv_obj_set_style_text_align(*val_out, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(*val_out, LV_ALIGN_CENTER, 75, y - 22);
    lv_obj_t *track = lv_obj_create(scr);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 240, 8);
    lv_obj_set_style_radius(track, 4, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(UI_LINE), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_remove_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, y + 6);
    lv_obj_t *bar = lv_obj_create(track);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 4, 8);
    lv_obj_set_style_radius(bar, 4, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(bar, LV_ALIGN_LEFT_MID, 0, 0);
    return bar;
}

static void build(cscreen_t *c)
{
    lv_obj_t *scr = ui_screen();
    c->scr = scr;
    memset(c->val, 0, sizeof(c->val));
    memset(c->bar, 0, sizeof(c->bar));
    for (int i = 0; i < MAX_W; i++) {
        c->red[i] = -1;
    }
    ui_title(scr, ICONS[c->icon], c->title);

    switch (c->tpl) {
    case TPL_GAUGE: {
        const cw_t *w = &c->w[0];
        const float red_from = w->wr > w->mn ? (w->wr - w->mn) / (w->mx - w->mn) : 2.0f;
        ui_ring_std(&c->ring, scr, red_from);
        static lv_point_precise_t pts[UI_CUSTOM_MAX][5][2];
        const int slot = (int)(c - s_cs);
        for (int i = 0; i <= 4; i++) {
            const float deg = UI_ARC_START + UI_ARC_SPAN * i / 4;
            ui_tick(scr, pts[slot][i], deg, 182, 192, 3, UI_SUB);
            const float a = deg * 3.14159265f / 180.0f;
            char b[12];
            ui_fmt_fixed(b, sizeof(b), w->mn + (w->mx - w->mn) * i / 4, w->mx - w->mn < 10 ? 1 : 0, false);
            ui_label(scr, &font_txt, UI_DIM, b, (int32_t)lroundf(166 * sinf(a)), (int32_t)lroundf(-166 * cosf(a)));
        }
        c->val[0] = ui_label(scr, &font_num_xl, UI_TEXT, "--", 0, UI_VALUE_Y);
        lv_obj_t *u = ui_label(scr, &font_txt, UI_SUB, label_of(w), 0, UI_UNIT_Y);
        lv_obj_set_style_text_letter_space(u, 2, 0);
        c->val[1] = ui_stat(scr, -80, 70, src_find(c->w[1].src)->icon, label_of(&c->w[1]));
        c->val[2] = ui_stat(scr, 80, 70, src_find(c->w[2].src)->icon, label_of(&c->w[2]));
        break;
    }
    case TPL_NUMBER: {
        const cw_t *w = &c->w[0];
        c->val[0] = ui_label(scr, &font_num_xl, UI_TEXT, "--", 0, -40);
        lv_obj_t *u = ui_label(scr, &font_txt_b, UI_SUB, label_of(w), 0, 18);
        lv_obj_set_style_text_letter_space(u, 2, 0);
        ui_hline(scr, 0, 52, 220, UI_LINE);
        c->val[1] = ui_stat(scr, -80, 90, src_find(c->w[1].src)->icon, label_of(&c->w[1]));
        c->val[2] = ui_stat(scr, 80, 90, src_find(c->w[2].src)->icon, label_of(&c->w[2]));
        break;
    }
    case TPL_QUAD:
        c->val[0] = ui_stat(scr, -82, -50, src_find(c->w[0].src)->icon, label_of(&c->w[0]));
        c->val[1] = ui_stat(scr, 82, -50, src_find(c->w[1].src)->icon, label_of(&c->w[1]));
        c->val[2] = ui_stat(scr, -82, 50, src_find(c->w[2].src)->icon, label_of(&c->w[2]));
        c->val[3] = ui_stat(scr, 82, 50, src_find(c->w[3].src)->icon, label_of(&c->w[3]));
        ui_hline(scr, 0, 20, 280, UI_LINE);
        break;
    case TPL_BARS:
        for (int i = 0; i < 3; i++) {
            c->bar[i] = bar_row(scr, &c->w[i], -50 + i * 70, &c->val[i]);
        }
        break;
    }
    c->timer = lv_timer_create(update_cb, UPDATE_MS, c);
    update_cb(c->timer);
}

static void destroy(cscreen_t *c)
{
    if (c->timer) {
        lv_timer_delete(c->timer);
        c->timer = NULL;
    }
    if (c->scr) {
        lv_obj_delete(c->scr);
        c->scr = NULL;
    }
}

/* ---------- NVS ---------- */

static void nvs_put(int slot, const char *json)
{
    nvs_handle_t h;
    char key[4] = {'s', (char)('0' + slot), 0};
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (json) {
        nvs_set_str(h, key, json);
    } else {
        nvs_erase_key(h, key);
    }
    nvs_commit(h);
    nvs_close(h);
}

/* ---------- Javno ---------- */

bool ui_custom_set(int slot, const char *json, bool show)
{
    if (slot < 0 || slot >= UI_CUSTOM_MAX) {
        return false;
    }
    cscreen_t tmp = {0};
    if (!def_parse(&tmp, json)) {
        ESP_LOGW(TAG, "Neispravan opis ekrana");
        return false;
    }
    cscreen_t *c = &s_cs[slot];
    const int id = UI_CUSTOM_FIRST + slot;
    const bool existed = c->used;

    /* zapamti je li bio vidljiv i gdje, da zamjena ne pomakne ekran */
    uint8_t order[UI_ID_MAX];
    const int n = ui_nav_get_order(order);
    const bool was_current = existed && ui_nav_current_id() == id;

    if (existed) {
        ui_nav_unregister(id);
        destroy(c);
    }
    *c = tmp;
    c->used = true;
    build(c);
    ui_nav_register(id, c->scr, false);
    if (existed) {
        ui_nav_set_order(order, n);
    } else if (show) {
        order[n < UI_ID_MAX ? n : UI_ID_MAX - 1] = (uint8_t)id;
        ui_nav_set_order(order, n < UI_ID_MAX ? n + 1 : n);
    }
    if (was_current || (!existed && show)) {
        ui_nav_jump_id(id);
    }

    char *s = def_json(c);
    nvs_put(slot, s);
    cJSON_free(s);
    ESP_LOGI(TAG, "Ekran %d: \"%s\" (%s)", slot, c->title, tpl_name(c->tpl));
    return true;
}

void ui_custom_delete(int slot)
{
    if (slot < 0 || slot >= UI_CUSTOM_MAX || !s_cs[slot].used) {
        return;
    }
    ui_nav_unregister(UI_CUSTOM_FIRST + slot);
    destroy(&s_cs[slot]);
    s_cs[slot].used = false;
    nvs_put(slot, NULL);
    ESP_LOGI(TAG, "Ekran %d obrisan", slot);
}

char *ui_custom_get_json(int slot)
{
    if (slot < 0 || slot >= UI_CUSTOM_MAX || !s_cs[slot].used) {
        return NULL;
    }
    return def_json(&s_cs[slot]);
}

const char *ui_custom_title(int slot)
{
    if (slot < 0 || slot >= UI_CUSTOM_MAX || !s_cs[slot].used) {
        return NULL;
    }
    return s_cs[slot].title;
}

void ui_custom_load_all(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    for (int slot = 0; slot < UI_CUSTOM_MAX; slot++) {
        char key[4] = {'s', (char)('0' + slot), 0};
        size_t len = 0;
        if (nvs_get_str(h, key, NULL, &len) != ESP_OK || len < 2 || len > 1024) {
            continue;
        }
        char *buf = malloc(len);
        if (buf && nvs_get_str(h, key, buf, &len) == ESP_OK) {
            cscreen_t *c = &s_cs[slot];
            if (def_parse(c, buf)) {
                c->used = true;
                build(c);
                ui_nav_register(UI_CUSTOM_FIRST + slot, c->scr, false);
            }
        }
        free(buf);
    }
    nvs_close(h);
}
