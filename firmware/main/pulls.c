#include "pulls.h"
#include "vdata.h"

#include <math.h>
#include <string.h>

#include "nvs.h"

#define NVS_NS "pulls"
#define TQ_TO_KS(nm, rpm) ((nm) * (rpm) / 9549.0f * 1.35962f)

pulls_t g_pulls;

static uint32_t s_count;
static uint32_t s_ms;           /* trajanje trenutnog poteza */

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_blob(h, "top", g_pulls.top, sizeof(g_pulls.top));
    nvs_set_blob(h, "best", &g_pulls.best, sizeof(g_pulls.best));
    nvs_set_blob(h, "bi", &g_pulls.best_info, sizeof(g_pulls.best_info));
    nvs_set_u32(h, "n", s_count);
    nvs_commit(h);
    nvs_close(h);
}

void pulls_init(void)
{
    memset(&g_pulls, 0, sizeof(g_pulls));
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t n = sizeof(g_pulls.top);
    if (nvs_get_blob(h, "top", g_pulls.top, &n) != ESP_OK || n != sizeof(g_pulls.top)) {
        memset(g_pulls.top, 0, sizeof(g_pulls.top));
    }
    n = sizeof(g_pulls.best);
    if (nvs_get_blob(h, "best", &g_pulls.best, &n) != ESP_OK || n != sizeof(g_pulls.best)) {
        memset(&g_pulls.best, 0, sizeof(g_pulls.best));
    }
    n = sizeof(g_pulls.best_info);
    if (nvs_get_blob(h, "bi", &g_pulls.best_info, &n) != ESP_OK || n != sizeof(g_pulls.best_info)) {
        memset(&g_pulls.best_info, 0, sizeof(g_pulls.best_info));
    }
    nvs_get_u32(h, "n", &s_count);
    nvs_close(h);
}

void pulls_reset(void)
{
    memset(g_pulls.top, 0, sizeof(g_pulls.top));
    memset(&g_pulls.best, 0, sizeof(g_pulls.best));
    memset(&g_pulls.best_info, 0, sizeof(g_pulls.best_info));
    g_pulls.changes++;
    save();
}

static void finish(void)
{
    pull_t *p = &g_pulls.live_info;
    g_pulls.active = false;
    /* vrijedi samo ako je bio pravi potez: barem 1500 o/min raspona i 1.2 s */
    if (p->rpm1 < p->rpm0 + 1500 || s_ms < 1200 || p->pk_ks == 0) {
        g_pulls.changes++;
        return;
    }
    p->when = ++s_count;
    g_pulls.last = g_pulls.live;
    g_pulls.last_info = *p;
    if (p->pk_ks > g_pulls.best_info.pk_ks) {
        g_pulls.best = g_pulls.live;
        g_pulls.best_info = *p;
    }
    /* umetni u top 10 po snazi */
    for (int i = 0; i < PULL_TOP; i++) {
        if (p->pk_ks > g_pulls.top[i].pk_ks) {
            memmove(&g_pulls.top[i + 1], &g_pulls.top[i], (PULL_TOP - 1 - i) * sizeof(pull_t));
            g_pulls.top[i] = *p;
            break;
        }
    }
    g_pulls.changes++;
    save();
}

void pulls_step(uint32_t dt_ms)
{
    const vdata_t *v = &g_vdata;
    const bool wot = v->throttle_pct > 85.0f || v->pedal_pct > 90.0f;

    if (!g_pulls.active) {
        if (wot && v->gear > 0 && v->rpm > 1500.0f) {
            memset(&g_pulls.live, 0, sizeof(g_pulls.live));
            memset(&g_pulls.live_info, 0, sizeof(g_pulls.live_info));
            g_pulls.live_info.gear = (int8_t)v->gear;
            g_pulls.live_info.rpm0 = (uint16_t)v->rpm;
            g_pulls.live_info.rpm1 = (uint16_t)v->rpm;
            g_pulls.live_info.spd0 = (uint16_t)lroundf(v->speed_kmh);
            g_pulls.active = true;
            s_ms = 0;
            g_pulls.changes++;
        }
        return;
    }

    /* kraj: pusten gas ili promjena brzine */
    if (!wot || v->gear != g_pulls.live_info.gear) {
        finish();
        return;
    }
    s_ms += dt_ms;
    pull_t *p = &g_pulls.live_info;
    const float rpm = v->rpm;
    if (rpm > p->rpm1) {
        p->rpm1 = (uint16_t)rpm;
    }
    p->spd1 = (uint16_t)lroundf(v->speed_kmh);
    const float nm = v->torque_nm > 0 ? v->torque_nm : 0;
    const float ks = TQ_TO_KS(nm, rpm);
    const int bin = (int)(rpm / 100.0f);
    if (bin >= 0 && bin < PULL_BINS) {
        if (ks > g_pulls.live.ks[bin]) {
            g_pulls.live.ks[bin] = (uint16_t)lroundf(ks);
        }
        if (nm > g_pulls.live.nm[bin]) {
            g_pulls.live.nm[bin] = (uint16_t)lroundf(nm);
        }
    }
    if (ks > p->pk_ks) {
        p->pk_ks = (uint16_t)lroundf(ks);
        p->pk_ks_rpm = (uint16_t)rpm;
    }
    if (nm > p->pk_nm) {
        p->pk_nm = (uint16_t)lroundf(nm);
        p->pk_nm_rpm = (uint16_t)rpm;
    }
    for (int i = 0; i < VDATA_CYL; i++) {
        const int k10 = (int)lroundf(v->knock_deg[i] * 10.0f);
        if (k10 < p->knock10) {
            p->knock10 = (int8_t)(k10 < -127 ? -127 : k10);
        }
    }
    g_pulls.changes++;
}
