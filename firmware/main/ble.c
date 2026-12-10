#include "ble.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_app_desc.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "cJSON.h"

#include "bsp/esp-bsp.h"
#include "bright.h"
#include "settings.h"
#include "ui.h"
#include "vdata.h"
#include "wifi_srv.h"
#include "ui_custom.h"
#include "ui_theme.h"
#include "rtc_pcf85063.h"
#include "xfer.h"
#include "pulls.h"
#include "gps.h"
#include "esp_timer.h"
#include "obd.h"
#include "disp.h"

#include <sys/time.h>
#include <time.h>

static const char *TAG = "ble";

#define DEV_NAME "TT Gauge"
#define LIVE_PERIOD_MS 100

/* 7a1fXXXX-5c3e-4b8a-9d2f-1e6b3c8a9000 (bajtovi obrnutim redom) */
#define TT_UUID(x) BLE_UUID128_INIT(0x00, 0x90, 0x8a, 0x3c, 0x6b, 0x1e, 0x2f, 0x9d, \
                                    0x8a, 0x4b, 0x3e, 0x5c, ((x) & 0xff), (((x) >> 8) & 0xff), 0x1f, 0x7a)

static const ble_uuid128_t s_svc_uuid = TT_UUID(0x0001);
static const ble_uuid128_t s_live_uuid = TT_UUID(0x0002);
static const ble_uuid128_t s_cfg_uuid = TT_UUID(0x0003);
static const ble_uuid128_t s_cmd_uuid = TT_UUID(0x0004);
static const ble_uuid128_t s_info_uuid = TT_UUID(0x0005);
static const ble_uuid128_t s_scr_uuid = TT_UUID(0x0006);
static const ble_uuid128_t s_xfer_uuid = TT_UUID(0x0007);
static const ble_uuid128_t s_stats_uuid = TT_UUID(0x0008);
static const ble_uuid128_t s_dtc_uuid = TT_UUID(0x0009);

enum { CHR_LIVE = 1, CHR_CFG, CHR_CMD, CHR_INFO, CHR_SCR, CHR_XFER, CHR_STATS, CHR_DTC };

enum { CMD_NONE = 0, CMD_WIFI_ON, CMD_WIFI_OFF, CMD_PAGE, CMD_BEST_RESET, CMD_REBOOT };

static uint8_t s_own_addr_type;
static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_live_handle;
static volatile bool s_live_sub;
static volatile int s_cmd;
static volatile int s_cmd_arg;
static volatile int64_t s_time_set;   /* vrijeme s mobitela (UTC), upis u RTC u radnoj niti */

static void advertise(void);

/* ---------- Paketi ---------- */

static void put16(uint8_t *p, int v)
{
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)((v >> 8) & 0xff);
}

static int clamp_i(float v, int lo, int hi)
{
    int i = (int)(v >= 0 ? v + 0.5f : v - 0.5f);
    return i < lo ? lo : (i > hi ? hi : i);
}

/* LIVE paket, 26 bajtova, little endian (vidi docs/PROTOCOL.md) */
static void put32(uint8_t *p, int32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int live_build(uint8_t *b)
{
    const vdata_t *v = &g_vdata;
    int now = 0;
    bright_get(NULL, NULL, &now);
    const int page = g_ui_ready ? ui_nav_current_id() : 0;
    put16(b + 0, clamp_i(v->rpm, 0, 65535));
    put16(b + 2, clamp_i(v->speed_kmh * 10, 0, 65535));
    b[4] = (uint8_t)(int8_t)v->gear;
    b[5] = (uint8_t)page;
    put16(b + 6, clamp_i(v->coolant_c * 10, -32768, 32767));
    put16(b + 8, clamp_i(v->oil_c * 10, -32768, 32767));
    put16(b + 10, clamp_i(v->intake_c * 10, -32768, 32767));
    put16(b + 12, clamp_i(v->map_kpa * 10, 0, 65535));
    b[14] = (uint8_t)clamp_i(v->load_pct, 0, 255);
    b[15] = (uint8_t)clamp_i(v->throttle_pct, 0, 255);
    put16(b + 16, clamp_i(v->lambda * 1000, 0, 65535));
    put16(b + 18, clamp_i(v->battery_v * 1000, 0, 65535));
    put16(b + 20, clamp_i(v->ign_deg * 10, -32768, 32767));
    put16(b + 22, clamp_i(v->torque_nm, -32768, 32767));
    b[24] = (uint8_t)((v->demo ? 1 : 0) | (wifi_srv_is_on() ? 2 : 0));
    b[25] = (uint8_t)now;
    /* --- prosirenje (sve sto pokazuju ekrani), od bajta 26 --- */
    b[26] = (uint8_t)clamp_i(v->pedal_pct, 0, 255);
    b[27] = (uint8_t)((g_gps.present ? 1 : 0) | (g_gps.fix ? 2 : 0) | (g_pulls.active ? 4 : 0));
    put16(b + 28, clamp_i(v->stft_pct * 10, -32768, 32767));
    put16(b + 30, clamp_i(v->ltft_pct * 10, -32768, 32767));
    put16(b + 32, clamp_i(v->maf_gs * 10, 0, 65535));
    put16(b + 34, clamp_i(v->cat_c, -32768, 32767));
    for (int i = 0; i < 6; i++) {
        b[36 + i] = (uint8_t)(int8_t)clamp_i(v->knock_deg[i] * 10, -127, 127);
    }
    float glat = 0, glon = 0;
    if (g_ui_ready) {
        ui_gforce_get(&glat, &glon);
    }
    put16(b + 42, clamp_i(glat * 100, -32768, 32767));
    put16(b + 44, clamp_i(glon * 100, -32768, 32767));
    put16(b + 46, clamp_i(g_gps.speed_kmh * 10, 0, 65535));
    put16(b + 48, clamp_i(g_gps.course * 10, 0, 3600));
    b[50] = (uint8_t)clamp_i(g_gps.sats, 0, 255);
    b[51] = 0;
    put32(b + 52, (int32_t)(g_gps.lat * 1e7));
    put32(b + 56, (int32_t)(g_gps.lon * 1e7));
    put16(b + 60, clamp_i(g_gps.alt_m, -32768, 32767));
    put16(b + 62, clamp_i(v->torque_nm > 0 ? v->torque_nm * v->rpm / 9549.0f * 1.35962f : 0, 0, 65535));
    uint32_t pts = 0, km = 0, med = 0;
    if (g_ui_ready) {
        ui_ghost_stats(&pts, &km, &med);
    }
    put32(b + 64, (int32_t)pts);
    put16(b + 68, clamp_i(v->lambda_target * 1000, 0, 65535));
    return 70;
}

static char *config_json(void)
{
    int day = 0, night = 0;
    bright_get(&day, &night, NULL);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "day", day);
    cJSON_AddNumberToObject(o, "night", night);
    cJSON_AddBoolToObject(o, "demo", g_settings.demo);
    cJSON_AddNumberToObject(o, "shift", g_settings.shift_rpm);
    cJSON_AddNumberToObject(o, "shift_cold", g_settings.shift_cold);
    cJSON_AddNumberToObject(o, "cold_oil", g_settings.cold_oil);
    cJSON_AddNumberToObject(o, "rot", g_settings.rot_x10);
    cJSON_AddBoolToObject(o, "auto_off", g_settings.auto_off);
    cJSON_AddNumberToObject(o, "off_delay", g_settings.off_delay_s);
    cJSON *th = cJSON_AddObjectToObject(o, "theme");
    cJSON_AddNumberToObject(th, "accent", g_theme.accent);
    cJSON_AddNumberToObject(th, "light", g_theme.light);
    cJSON_AddNumberToObject(th, "ice", g_theme.ice);
    cJSON_AddNumberToObject(th, "deep", g_theme.deep);
    cJSON_AddNumberToObject(th, "warn", g_theme.warn);
    cJSON_AddNumberToObject(th, "text", g_theme.text);
    cJSON_AddNumberToObject(th, "ring", g_theme.ring_style);
    cJSON_AddNumberToObject(th, "seg_n", g_theme.seg_n);
    cJSON_AddNumberToObject(th, "seg_w", g_theme.seg_w);
    cJSON_AddNumberToObject(th, "glow", g_theme.glow);
    cJSON *arr = cJSON_AddArrayToObject(o, "order");
    for (int i = 0; i < g_settings.order_n; i++) {
        cJSON_AddItemToArray(arr, cJSON_CreateNumber(g_settings.order[i]));
    }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

/* Povijest: najbolji potezi, 0-100 / 100-200, bodovi maskote */
static char *stats_json(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(o, "pulls");
    for (int i = 0; i < PULL_TOP; i++) {
        const pull_t *p = &g_pulls.top[i];
        if (!p->pk_ks) {
            break;
        }
        cJSON *x = cJSON_CreateObject();
        cJSON_AddNumberToObject(x, "ks", p->pk_ks);
        cJSON_AddNumberToObject(x, "ks_rpm", p->pk_ks_rpm);
        cJSON_AddNumberToObject(x, "nm", p->pk_nm);
        cJSON_AddNumberToObject(x, "nm_rpm", p->pk_nm_rpm);
        cJSON_AddNumberToObject(x, "r0", p->rpm0);
        cJSON_AddNumberToObject(x, "r1", p->rpm1);
        cJSON_AddNumberToObject(x, "s0", p->spd0);
        cJSON_AddNumberToObject(x, "s1", p->spd1);
        cJSON_AddNumberToObject(x, "g", p->gear);
        cJSON_AddNumberToObject(x, "k", p->knock10 / 10.0);
        cJSON_AddItemToArray(arr, x);
    }
    uint32_t a = 0, b = 0, pts = 0, km = 0, med = 0;
    if (g_ui_ready) {
        ui_perf_bests(&a, &b);
        ui_ghost_stats(&pts, &km, &med);
    }
    cJSON_AddNumberToObject(o, "t0100", a);
    cJSON_AddNumberToObject(o, "t100200", b);
    cJSON *gh = cJSON_AddObjectToObject(o, "ghost");
    cJSON_AddNumberToObject(gh, "pts", pts);
    cJSON_AddNumberToObject(gh, "km", km);
    cJSON_AddNumberToObject(gh, "med", med);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static char *info_json(void)
{
    const esp_app_desc_t *d = esp_app_get_description();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "fw", d->version);
    cJSON_AddStringToObject(o, "name", DEV_NAME);
    cJSON_AddNumberToObject(o, "xfer", 1);   /* zna primati datoteke preko Bluetootha */
    cJSON *w = cJSON_AddObjectToObject(o, "wifi");
    cJSON_AddBoolToObject(w, "on", wifi_srv_is_on());
    cJSON_AddStringToObject(w, "ssid", wifi_srv_ssid());
    cJSON_AddStringToObject(w, "pass", wifi_srv_pass());
    cJSON_AddStringToObject(w, "ip", WIFI_AP_IP);
    cJSON_AddStringToObject(w, "err", wifi_srv_err());
    cJSON *g = cJSON_AddObjectToObject(o, "gps");
    cJSON_AddBoolToObject(g, "present", g_gps.present);
    cJSON_AddBoolToObject(g, "fix", g_gps.fix);
    cJSON_AddStringToObject(g, "diag", g_gps_diag);
    extern volatile uint32_t g_rot_calls, g_rot_frames;
    extern volatile int g_rot_state;
    cJSON *rt = cJSON_AddObjectToObject(o, "rot");
    cJSON_AddNumberToObject(rt, "a", g_settings.rot_x10);
    cJSON_AddNumberToObject(rt, "st", g_rot_state);
    cJSON_AddNumberToObject(rt, "c", g_rot_calls);
    cJSON_AddNumberToObject(rt, "f", g_rot_frames);
    cJSON *ob = cJSON_AddObjectToObject(o, "obd");
    cJSON_AddBoolToObject(ob, "on", g_obd.connected);
    cJSON_AddStringToObject(ob, "st", g_obd.status);
    cJSON_AddBoolToObject(ob, "oilw", g_obd.oil_from_coolant);
    cJSON_AddNumberToObject(ob, "dtc", g_obd.dtc_valid ? g_obd.dtc_n : -1);
    cJSON_AddNumberToObject(o, "heap", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddBoolToObject(o, "boot_custom", access("/data/boot.png", F_OK) == 0);
    cJSON *cus = cJSON_AddArrayToObject(o, "custom");
    for (int i = 0; i < UI_CUSTOM_MAX; i++) {
        const char *t = g_ui_ready ? ui_custom_title(i) : NULL;
        if (t) {
            cJSON *x = cJSON_CreateObject();
            cJSON_AddNumberToObject(x, "s", i);
            cJSON_AddStringToObject(x, "t", t);
            cJSON_AddItemToArray(cus, x);
        }
    }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static void config_apply(const char *json)
{
    cJSON *o = cJSON_Parse(json);
    if (!o) {
        ESP_LOGW(TAG, "CONFIG: neispravan JSON");
        return;
    }
    const cJSON *day = cJSON_GetObjectItem(o, "day");
    const cJSON *night = cJSON_GetObjectItem(o, "night");
    const cJSON *demo = cJSON_GetObjectItem(o, "demo");
    const cJSON *order = cJSON_GetObjectItem(o, "order");

    bool save = false;
    const cJSON *sh = cJSON_GetObjectItem(o, "shift");
    const cJSON *shc = cJSON_GetObjectItem(o, "shift_cold");
    const cJSON *co = cJSON_GetObjectItem(o, "cold_oil");
    if (cJSON_IsNumber(sh) && sh->valueint >= 2000 && sh->valueint <= 9000) {
        g_settings.shift_rpm = (uint16_t)sh->valueint;
        save = true;
    }
    if (cJSON_IsNumber(shc) && shc->valueint >= 2000 && shc->valueint <= 9000) {
        g_settings.shift_cold = (uint16_t)shc->valueint;
        save = true;
    }
    if (cJSON_IsNumber(co) && co->valueint >= 20 && co->valueint <= 120) {
        g_settings.cold_oil = (uint8_t)co->valueint;
        save = true;
    }
    const cJSON *rot = cJSON_GetObjectItem(o, "rot");
    if (cJSON_IsNumber(rot) && rot->valueint >= -300 && rot->valueint <= 300) {
        g_settings.rot_x10 = (int16_t)rot->valueint;
        bsp_display_lock(-1);
        disp_set_rotation(ROT_ACTUAL_X10());
        bsp_display_unlock();
        save = true;
    }
    const cJSON *ao = cJSON_GetObjectItem(o, "auto_off");
    if (cJSON_IsBool(ao)) {
        g_settings.auto_off = cJSON_IsTrue(ao);
        save = true;
    }
    const cJSON *aod = cJSON_GetObjectItem(o, "off_delay");
    if (cJSON_IsNumber(aod) && aod->valueint >= 10 && aod->valueint <= 250) {
        g_settings.off_delay_s = (uint8_t)aod->valueint;
        save = true;
    }
    /* izgled: sprema se i zaslon se ponovno pokrene da se svi ekrani iscrtaju u novim bojama */
    const cJSON *th = cJSON_GetObjectItem(o, "theme");
    if (cJSON_IsObject(th)) {
        ui_theme_t t = g_theme;
        const cJSON *it;
#define TH_U32(k, f) if (cJSON_IsNumber(it = cJSON_GetObjectItem(th, k))) t.f = (uint32_t)it->valuedouble & 0xFFFFFF
#define TH_U8(k, f, lo, hi) if (cJSON_IsNumber(it = cJSON_GetObjectItem(th, k)) && it->valueint >= lo && it->valueint <= hi) t.f = (uint8_t)it->valueint
        TH_U32("accent", accent);
        TH_U32("light", light);
        TH_U32("ice", ice);
        TH_U32("deep", deep);
        TH_U32("warn", warn);
        TH_U32("text", text);
        TH_U8("ring", ring_style, 0, 1);
        TH_U8("seg_n", seg_n, 24, 72);
        TH_U8("seg_w", seg_w, 3, 16);
        TH_U8("glow", glow, 0, 255);
#undef TH_U32
#undef TH_U8
        g_theme = t;
        theme_save();
        s_cmd = CMD_REBOOT;
    }
    if (cJSON_IsBool(demo)) {
        g_settings.demo = cJSON_IsTrue(demo);
        g_vdata.demo = g_settings.demo && !g_obd.connected;
        save = true;
    }
    uint8_t ids[UI_ID_MAX];
    int n = 0;
    if (cJSON_IsArray(order)) {
        const cJSON *it;
        cJSON_ArrayForEach(it, order) {
            if (cJSON_IsNumber(it) && it->valueint >= 0 && it->valueint < UI_ID_MAX && n < UI_ID_MAX) {
                ids[n++] = (uint8_t)it->valueint;
            }
        }
    }

    if (!g_ui_ready) {
        cJSON_Delete(o);
        return; /* zaslon se jos pali */
    }
    bsp_display_lock(-1);
    if (cJSON_IsNumber(day) || cJSON_IsNumber(night)) {
        int d0 = 0, n0 = 0;
        bright_get(&d0, &n0, NULL);
        bright_set(cJSON_IsNumber(day) ? day->valueint : d0, cJSON_IsNumber(night) ? night->valueint : n0);
    }
    if (n > 0) {
        ui_nav_set_order(ids, n);
        g_settings.order_n = (uint8_t)ui_nav_get_order(g_settings.order);
        save = true;
    }
    bsp_display_unlock();

    if (save) {
        settings_save();
    }
    cJSON_Delete(o);
}

/* SCREEN: {"op":"set","slot":0,"def":{...}} | {"op":"del","slot":0} | {"op":"sel","slot":0}
 * Citanje vraca opis odabranog utora ("sel") ili {} ako je prazan. */
static int s_scr_sel;

static void screen_op(const char *json)
{
    cJSON *o = cJSON_Parse(json);
    if (!o) {
        return;
    }
    const cJSON *op = cJSON_GetObjectItem(o, "op");
    const cJSON *slot = cJSON_GetObjectItem(o, "slot");
    const int sl = cJSON_IsNumber(slot) ? slot->valueint : -1;
    if (cJSON_IsString(op) && sl >= 0 && sl < UI_CUSTOM_MAX) {
        if (!strcmp(op->valuestring, "sel")) {
            s_scr_sel = sl;
        } else if (g_ui_ready && !strcmp(op->valuestring, "set")) {
            const cJSON *def = cJSON_GetObjectItem(o, "def");
            char *d = def ? cJSON_PrintUnformatted(def) : NULL;
            if (d) {
                bsp_display_lock(-1);
                ui_custom_set(sl, d, true);
                g_settings.order_n = (uint8_t)ui_nav_get_order(g_settings.order);
                bsp_display_unlock();
                cJSON_free(d);
                settings_save();
            }
        } else if (g_ui_ready && !strcmp(op->valuestring, "del")) {
            bsp_display_lock(-1);
            ui_custom_delete(sl);
            g_settings.order_n = (uint8_t)ui_nav_get_order(g_settings.order);
            bsp_display_unlock();
            settings_save();
        }
    }
    cJSON_Delete(o);
}

static void cmd_parse(const char *s)
{
    if (strcmp(s, "dtc:read") == 0) {
        obd_dtc_read();
        return;
    }
    if (strcmp(s, "dtc:clear") == 0) {
        obd_dtc_clear();
        return;
    }
    if (strcmp(s, "pulls:reset") == 0) {
        pulls_reset();
        return;
    }
    if (xfer_cmd(s)) {
        return; /* prijenos datoteke (firmware / boot slika) */
    }
    if (strcmp(s, "wifi:on") == 0) {
        s_cmd = CMD_WIFI_ON;
    } else if (strcmp(s, "wifi:off") == 0) {
        s_cmd = CMD_WIFI_OFF;
    } else if (strncmp(s, "page:", 5) == 0) {
        s_cmd_arg = atoi(s + 5);
        s_cmd = CMD_PAGE;
    } else if (strcmp(s, "best:reset") == 0) {
        s_cmd = CMD_BEST_RESET;
    } else if (strcmp(s, "reboot") == 0) {
        s_cmd = CMD_REBOOT;
    } else if (strncmp(s, "time:", 5) == 0) {
        const long long t = atoll(s + 5);
        if (t > 1700000000LL) {   /* razumna vrijednost (nakon 2023.) */
            s_time_set = t;
        }
    } else {
        ESP_LOGW(TAG, "Nepoznata naredba: %s", s);
    }
}

/* ---------- GATT ---------- */

static int append_str(struct os_mbuf *om, char *s)
{
    if (!s) {
        return BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    int rc = os_mbuf_append(om, s, strlen(s));
    cJSON_free(s);
    return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

/* greske iz auta: {"ok":true,"valid":true,"age":12,"list":[{"c":"P0301","p":0}]} */
static char *dtc_json(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", g_obd.connected);
    cJSON_AddBoolToObject(o, "valid", g_obd.dtc_valid);
    cJSON_AddNumberToObject(o, "age", g_obd.dtc_valid ? (esp_timer_get_time() / 1000 - g_obd.dtc_read_ms) / 1000 : -1);
    cJSON_AddBoolToObject(o, "busy", g_obd.dtc_busy);
    cJSON_AddNumberToObject(o, "mods", g_obd.vag_valid ? g_obd.vag_mods : -1);
    cJSON *v = cJSON_AddArrayToObject(o, "v");   /* [modul, kod, status] */
    for (int i = 0; i < g_obd.vag_n; i++) {
        cJSON *e = cJSON_CreateArray();
        cJSON_AddItemToArray(e, cJSON_CreateNumber(g_obd.vag[i].mod));
        cJSON_AddItemToArray(e, cJSON_CreateNumber(g_obd.vag[i].code));
        cJSON_AddItemToArray(e, cJSON_CreateNumber(g_obd.vag[i].status));
        cJSON_AddItemToArray(v, e);
    }
    cJSON *l = cJSON_AddArrayToObject(o, "list");
    for (int i = 0; i < g_obd.dtc_n; i++) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "c", g_obd.dtc[i].code);
        cJSON_AddNumberToObject(e, "p", g_obd.dtc[i].pending ? 1 : 0);
        cJSON_AddItemToArray(l, e);
    }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static int chr_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    const int which = (int)(intptr_t)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        switch (which) {
        case CHR_LIVE: {
            uint8_t b[80];
            const int n = live_build(b);
            return os_mbuf_append(ctxt->om, b, n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        case CHR_CFG:
            return append_str(ctxt->om, config_json());
        case CHR_INFO:
            return append_str(ctxt->om, info_json());
        case CHR_SCR: {
            char *j = g_ui_ready ? ui_custom_get_json(s_scr_sel) : NULL;
            if (!j) {
                return os_mbuf_append(ctxt->om, "{}", 2) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            return append_str(ctxt->om, j);
        }
        case CHR_XFER:
            return append_str(ctxt->om, xfer_status_json());
        case CHR_STATS:
            return append_str(ctxt->om, stats_json());
        case CHR_DTC:
            return append_str(ctxt->om, dtc_json());
        default:
            return BLE_ATT_ERR_READ_NOT_PERMITTED;
        }
    }

    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char buf[512];
        uint16_t len = 0;
        if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf) - 1, &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (which == CHR_XFER) {
            xfer_data((const uint8_t *)buf, len);
            return 0;
        }
        buf[len] = 0;
        if (which == CHR_CFG) {
            config_apply(buf);
            return 0;
        }
        if (which == CHR_CMD) {
            cmd_parse(buf);
            return 0;
        }
        if (which == CHR_SCR) {
            screen_op(buf);
            return 0;
        }
        return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_live_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_LIVE,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_live_handle,
            },
            {
                .uuid = &s_cfg_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_CFG,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid = &s_cmd_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_CMD,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &s_info_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_INFO,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &s_scr_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_SCR,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid = &s_xfer_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_XFER,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &s_stats_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_STATS,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &s_dtc_uuid.u,
                .access_cb = chr_access,
                .arg = (void *)CHR_DTC,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {0},
        },
    },
    {0},
};

/* ---------- GAP ---------- */

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn = event->connect.conn_handle;
            ESP_LOGI(TAG, "Mobitel spojen");
        } else {
            advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Mobitel odspojen");
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_live_sub = false;
        advertise();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_live_handle) {
            s_live_sub = event->subscribe.cur_notify;
        }
        break;
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU %d", event->mtu.value);
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    default:
        break;
    }
    return 0;
}

static void advertise(void)
{
    struct ble_hs_adv_fields f;
    memset(&f, 0, sizeof(f));
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = &s_svc_uuid;
    f.num_uuids128 = 1;
    f.uuids128_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&f);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv fields %d", rc);
        return;
    }

    struct ble_hs_adv_fields r;
    memset(&r, 0, sizeof(r));
    r.name = (uint8_t *)DEV_NAME;
    r.name_len = strlen(DEV_NAME);
    r.name_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&r);

    struct ble_gap_adv_params p;
    memset(&p, 0, sizeof(p));
    p.conn_mode = BLE_GAP_CONN_MODE_UND;
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "adv start %d", rc);
    }
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    advertise();
    ESP_LOGI(TAG, "Bluetooth spreman: \"%s\"", DEV_NAME);
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE reset %d", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* Salje LIVE podatke i izvrsava naredbe izvan BLE niti */
static void worker_task(void *param)
{
    (void)param;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(LIVE_PERIOD_MS));

        const int64_t ts = s_time_set;
        if (ts) {
            s_time_set = 0;
            struct timeval tv = { .tv_sec = (time_t)ts, .tv_usec = 0 };
            settimeofday(&tv, NULL);
            if (pcf_rtc_write((time_t)ts) != ESP_OK) {
                ESP_LOGW(TAG, "Upis vremena u RTC nije uspio");
            } else {
                ESP_LOGI(TAG, "Vrijeme postavljeno s mobitela");
            }
        }

        const int cmd = s_cmd;
        if (cmd != CMD_NONE && g_ui_ready) {
            s_cmd = CMD_NONE;
            switch (cmd) {
            case CMD_WIFI_ON:
                wifi_srv_start();
                break;
            case CMD_WIFI_OFF:
                wifi_srv_stop();
                break;
            case CMD_PAGE:
                bsp_display_lock(-1);
                ui_nav_goto_id(s_cmd_arg);
                bsp_display_unlock();
                break;
            case CMD_BEST_RESET:
                bsp_display_lock(-1);
                ui_perf_reset_best();
                bsp_display_unlock();
                break;
            case CMD_REBOOT:
                vTaskDelay(pdMS_TO_TICKS(300));
                esp_restart();
                break;
            default:
                break;
            }
        }

        if (s_conn != BLE_HS_CONN_HANDLE_NONE && s_live_sub && !xfer_active()) {
            uint8_t b[80];
            const int n = live_build(b);
            struct os_mbuf *om = ble_hs_mbuf_from_flat(b, n);
            if (om) {
                ble_gatts_notify_custom(s_conn, s_live_handle, om);
            }
        }
    }
}

bool ble_connected(void)
{
    return s_conn != BLE_HS_CONN_HANDLE_NONE;
}

void ble_start(void)
{
    xfer_init();
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init: %s", esp_err_to_name(err));
        return;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    int rc = ble_gatts_count_cfg(s_svcs);
    if (rc == 0) {
        rc = ble_gatts_add_svcs(s_svcs);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "GATT %d", rc);
        return;
    }
    ble_svc_gap_device_name_set(DEV_NAME);

    nimble_port_freertos_init(host_task);
    xTaskCreate(worker_task, "ble_work", 6144, NULL, 3, NULL);
}
