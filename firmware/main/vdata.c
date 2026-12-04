#include "vdata.h"

#include <math.h>

vdata_t g_vdata = {
    .rpm = 850.0f,
    .intake_c = 30.0f,
    .coolant_c = 90.0f,
    .oil_c = 95.0f,
    .map_kpa = 35.0f,
    .baro_kpa = 100.0f,
    .battery_v = 14.1f,
    .lambda = 1.0f,
    .lambda_target = 1.0f,
    .demo = true,
};

/* km/h po okretaju za stupnjeve 1-6 (priblizno) */
static const float s_ratio[7] = {0.0f, 0.0085f, 0.0145f, 0.0210f, 0.0270f, 0.0330f, 0.0380f};

typedef enum { DEMO_IDLE, DEMO_ACCEL, DEMO_COAST } demo_phase_t;

static demo_phase_t s_phase = DEMO_IDLE;
static uint32_t s_phase_ms;
static uint32_t s_total_ms;
static uint32_t s_rand = 12345;

static float frand(void) /* 0..1 */
{
    s_rand = s_rand * 1103515245u + 12345u;
    return ((s_rand >> 8) & 0xFFFF) / 65535.0f;
}

static float approach(float cur, float target, float k)
{
    return cur + (target - cur) * k;
}

/* Okvirna krivulja momenta BUB (320 Nm na 2500-3000, oko 250 KS na 6300) */
static float torque_curve(float rpm)
{
    if (rpm < 1000.0f) {
        return 220.0f;
    }
    if (rpm < 2750.0f) {
        return 220.0f + (rpm - 1000.0f) * (100.0f / 1750.0f);
    }
    if (rpm < 4500.0f) {
        return 320.0f - (rpm - 2750.0f) * (15.0f / 1750.0f);
    }
    return 305.0f - (rpm - 4500.0f) * (45.0f / 2500.0f);
}

void vdata_demo_update(uint32_t dt_ms)
{
    vdata_t *v = &g_vdata;
    const float k = dt_ms / 33.0f; /* skaliranje na korak od ~33 ms */
    const float kf = 0.15f * k > 1.0f ? 1.0f : 0.15f * k;
    s_phase_ms += dt_ms;
    s_total_ms += dt_ms;

    float thr = 0.0f;
    switch (s_phase) {
    case DEMO_IDLE:
        v->gear = 0;
        v->speed_kmh = 0.0f;
        v->rpm = 850.0f + 15.0f * sinf(s_total_ms * 0.01f);
        thr = 0.0f;
        if (s_phase_ms > 3000) {
            s_phase = DEMO_ACCEL;
            s_phase_ms = 0;
            v->gear = 1;
            v->rpm = 3500.0f;
        }
        break;

    case DEMO_ACCEL:
        thr = 100.0f;
        v->rpm += (40.0f - v->gear * 5.0f) * k;
        if (v->rpm >= VDATA_RPM_RED && v->gear < 6) {
            v->gear++;
            v->rpm = v->speed_kmh / s_ratio[v->gear];
        }
        if (v->rpm > VDATA_RPM_RED) {
            v->rpm = VDATA_RPM_RED;
        }
        v->speed_kmh = v->rpm * s_ratio[v->gear];
        if (v->speed_kmh >= 205.0f) {
            s_phase = DEMO_COAST;
            s_phase_ms = 0;
        }
        break;

    case DEMO_COAST:
        thr = 0.0f;
        v->rpm -= 25.0f * k;
        if (v->rpm < 1800.0f && v->gear > 1) {
            const float speed = v->rpm * s_ratio[v->gear];
            v->gear--;
            v->rpm = speed / s_ratio[v->gear];
        }
        v->speed_kmh = v->rpm * s_ratio[v->gear];
        if (v->gear == 1 && v->speed_kmh < 5.0f) {
            s_phase = DEMO_IDLE;
            s_phase_ms = 0;
        }
        break;
    }

    if (v->rpm < 0.0f) {
        v->rpm = 0.0f;
    }
    if (v->speed_kmh < 0.0f) {
        v->speed_kmh = 0.0f;
    }

    const bool wot = thr > 50.0f;
    const bool cut = s_phase == DEMO_COAST;

    v->pedal_pct = approach(v->pedal_pct, thr, kf * 2.0f > 1.0f ? 1.0f : kf * 2.0f);
    v->throttle_pct = approach(v->throttle_pct, wot ? 98.0f : (cut ? 0.0f : 3.5f), kf);
    v->map_kpa = approach(v->map_kpa, wot ? 97.0f : (cut ? 24.0f : 34.0f), kf);
    v->baro_kpa = 100.5f;
    v->load_pct = approach(v->load_pct, wot ? 92.0f : (cut ? 0.0f : 21.0f), kf);
    v->ign_deg = approach(v->ign_deg, wot ? 14.0f + v->rpm / 700.0f : (cut ? 28.0f : 12.0f), kf);
    v->maf_gs = approach(v->maf_gs, wot ? v->rpm * 0.033f : (cut ? 2.0f : 4.2f), kf);
    v->lambda_target = wot ? 0.88f : 1.0f;
    {
        float lt = cut ? 1.6f : v->lambda_target + 0.02f * sinf(s_total_ms * 0.004f);
        v->lambda = approach(v->lambda, lt, kf);
    }
    v->stft_pct = 2.5f * sinf(s_total_ms * 0.0021f) + (frand() - 0.5f);
    v->ltft_pct = 1.6f;
    v->torque_nm = approach(v->torque_nm, wot ? torque_curve(v->rpm) : (cut ? -25.0f : 18.0f), kf);
    v->battery_v = 14.05f + 0.1f * sinf(s_total_ms * 0.0007f);
    /* katalizator: grije se s opterecenjem, sporo (toplinska tromost) */
    {
        const float tgt = (cut ? 380.0f : 430.0f) + v->load_pct * 4.6f + v->rpm * 0.012f;
        v->cat_c = approach(v->cat_c < 20.0f ? 20.0f : v->cat_c, tgt, 0.0025f * k);
    }

    /* Povremeno malo povucenog paljenja na pojedinim cilindrima pod punim gasom */
    for (int i = 0; i < VDATA_CYL; i++) {
        v->knock_deg[i] = approach(v->knock_deg[i], 0.0f, 0.02f * k);
        if (wot && v->rpm > 3500.0f && frand() < 0.004f * k) {
            v->knock_deg[i] = -(0.75f * (1 + (int)(frand() * 3.0f)));
        }
        if (v->knock_deg[i] > -0.05f) {
            v->knock_deg[i] = 0.0f;
        }
    }

    v->intake_c = 31.0f + 3.0f * sinf(s_total_ms * 0.0003f);
    /* hladan start: voda se zagrije za ~2 min, ulje za ~3 min (kao pravi motor) */
    {
        const float wc = fminf(1.0f, s_total_ms / 120000.0f);
        const float wo = fminf(1.0f, s_total_ms / 180000.0f);
        const float ec = 1.0f - (1.0f - wc) * (1.0f - wc);
        const float eo = 1.0f - (1.0f - wo) * (1.0f - wo);
        v->coolant_c = 28.0f + (90.0f - 28.0f) * ec + 2.0f * ec * sinf(s_total_ms * 0.0001f);
        v->oil_c = 24.0f + (102.0f - 24.0f) * eo + 6.0f * eo * sinf(s_total_ms * 0.00007f);
    }
}
