#include "ui.h"
#include "ui_theme.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "bsp/esp-bsp.h"
/* qmi8658.h ponovno definira M_PI iz math.h; uklonimo ga da nema upozorenja. */
#undef M_PI
#include "qmi8658.h"

/* G-metar: kuglica u krugu trenja s tragom, prstenovi 0,5 g i 1,0 g,
 * ukupni, uzduzni i bocni g, vrsne vrijednosti drzane 15 s.
 * Koristi senzor pokreta na plocici (QMI8658). */

static const char *TAG = "gforce";

#define CX 233
#define CY 233
#define R_1G        160     /* polumjer koji odgovara 1,0 g */
#define BALL_D      26
#define TRAIL_N     12
#define UPDATE_MS   33
#define CAL_SAMPLES 30
#define PEAK_HOLD_MS 15000
#define G_STD       9.80665f

#define G_RING_MAX  1.5f      /* vanjski luk: ukupni g do 1,5 */
#define BALL_MAX_G  1.15f

typedef struct {
    float val;
    uint32_t t;
} peak_t;

static qmi8658_dev_t s_imu;
static bool s_imu_ok;

/* Senzor se cita u vlastitoj niti: crtanje zaslona nikad ne ceka I2C sabirnicu. */
static volatile float s_acc[3];
static volatile bool s_acc_ok;

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"

static volatile bool s_imu_pause;

/* Za gasenje: nit vise ne cita senzor, a senzor dobiva postavke za budjenje pokretom. */
qmi8658_dev_t *ui_gforce_imu_take(void)
{
    s_imu_pause = true;
    vTaskDelay(pdMS_TO_TICKS(UPDATE_MS * 2 + 20));
    return s_imu_ok ? &s_imu : NULL;
}

static void imu_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_imu_pause) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        qmi8658_data_t d;
        if (qmi8658_read_sensor_data(&s_imu, &d) == ESP_OK) {
            s_acc[0] = d.accelX;
            s_acc[1] = d.accelY;
            s_acc[2] = d.accelZ;
            s_acc_ok = true;
        }
        vTaskDelay(pdMS_TO_TICKS(UPDATE_MS));
    }
}
#endif

static bool imu_get(float a[3])
{
#ifdef ESP_PLATFORM
    if (!s_acc_ok) {
        return false;
    }
    a[0] = s_acc[0];
    a[1] = s_acc[1];
    a[2] = s_acc[2];
    return true;
#else
    qmi8658_data_t d;
    if (qmi8658_read_sensor_data(&s_imu, &d) != ESP_OK) {
        return false;
    }
    a[0] = d.accelX;
    a[1] = d.accelY;
    a[2] = d.accelZ;
    return true;
#endif
}

static float s_g0[3];          /* vektor gravitacije iz kalibracije, m/s2 */
static float s_acc_sum[3];
static int s_cal_n;
static int s_lat_axis, s_lon_axis;

static float s_lat, s_lon;     /* filtrirano, u g */
static lv_obj_t *s_ball;
static lv_obj_t *s_halo;
static ui_ring_t s_ring;
static lv_obj_t *s_trail[TRAIL_N];
static int s_trail_head;
static int s_tick;

static lv_obj_t *s_total_lbl;
static lv_obj_t *s_lat_lbl;
static lv_obj_t *s_lon_lbl;
static lv_obj_t *s_peak_lbl;
static peak_t s_pk_acc, s_pk_brk, s_pk_cor;

static lv_obj_t *circle_make(lv_obj_t *parent, int32_t d, uint32_t border, int32_t bw, bool fill)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    if (fill) {
        lv_obj_set_style_bg_color(o, lv_color_hex(border), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    } else {
        lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
        lv_obj_set_style_border_width(o, bw, 0);
    }
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(o, LV_ALIGN_CENTER, 0, 0);
    return o;
}

static void fmt_g(char *buf, size_t n, float g)
{
    const int v = (int)lroundf(fabsf(g) * 100.0f);
    lv_snprintf(buf, n, "%d.%02d", v / 100, v % 100);
}

static void peak_update(peak_t *p, float v, uint32_t now)
{
    if (v > p->val || now - p->t > PEAK_HOLD_MS) {
        p->val = v;
        p->t = now;
    }
}

/* Os s najvecom gravitacijom je "gore"; ostale dvije su bocna i uzduzna.
 * Polozeno na stol: gravitacija na Z, bocno X, uzduzno Y.
 * Uspravno u tabli:  gravitacija na Y, bocno X, uzduzno Z. */
static void axes_from_gravity(void)
{
    const float ax = fabsf(s_g0[0]), ay = fabsf(s_g0[1]), az = fabsf(s_g0[2]);
    if (az >= ax && az >= ay) {
        s_lat_axis = 0;
        s_lon_axis = 1;
    } else if (ay >= ax) {
        s_lat_axis = 0;
        s_lon_axis = 2;
    } else {
        s_lat_axis = 1;
        s_lon_axis = 2;
    }
}

static void gforce_update(lv_timer_t *t)
{
    (void)t;
    if (!s_imu_ok) {
        return;
    }
    float a[3];
    if (!imu_get(a)) {
        return;
    }

    if (s_cal_n < CAL_SAMPLES) {
        for (int i = 0; i < 3; i++) {
            s_acc_sum[i] += a[i];
        }
        if (++s_cal_n == CAL_SAMPLES) {
            for (int i = 0; i < 3; i++) {
                s_g0[i] = s_acc_sum[i] / CAL_SAMPLES;
            }
            axes_from_gravity();
            lv_label_set_text(s_total_lbl, "0.00");
            ESP_LOGI(TAG, "Kalibrirano, gravitacija %.2f %.2f %.2f",
                     (double)s_g0[0], (double)s_g0[1], (double)s_g0[2]);
        }
        return;
    }

    const float lat_raw = (a[s_lat_axis] - s_g0[s_lat_axis]) / G_STD;
    const float lon_raw = (a[s_lon_axis] - s_g0[s_lon_axis]) / G_STD;
    s_lat += 0.3f * (lat_raw - s_lat);
    s_lon += 0.3f * (lon_raw - s_lon);

    /* Kuglica: polozaj u krugu, ograniceno na 1,3 g */
    float px = s_lat * R_1G;
    float py = s_lon * R_1G;
    const float r = sqrtf(px * px + py * py);
    const float rmax = BALL_MAX_G * R_1G;
    if (r > rmax) {
        px *= rmax / r;
        py *= rmax / r;
    }
    const int32_t bx = (int32_t)lroundf(px);
    const int32_t by = (int32_t)lroundf(py);
    lv_obj_align(s_ball, LV_ALIGN_CENTER, bx, by);
    lv_obj_align(s_halo, LV_ALIGN_CENTER, bx, by);

    /* Trag: svaki drugi korak nova tockica, starije blijede */
    if ((s_tick++ & 1) == 0) {
        lv_obj_align(s_trail[s_trail_head], LV_ALIGN_CENTER, bx, by);
        s_trail_head = (s_trail_head + 1) % TRAIL_N;
        for (int i = 0; i < TRAIL_N; i++) {
            const int age = (s_trail_head - 1 - i + TRAIL_N) % TRAIL_N;
            const lv_opa_t opa = (lv_opa_t)(LV_OPA_60 * (TRAIL_N - age) / TRAIL_N);
            lv_obj_set_style_bg_opa(s_trail[i], opa, 0);
        }
    }

    const uint32_t now = lv_tick_get();
    const float total = sqrtf(s_lat * s_lat + s_lon * s_lon);
    peak_update(&s_pk_acc, s_lon < 0 ? -s_lon : 0.0f, now);
    peak_update(&s_pk_brk, s_lon > 0 ? s_lon : 0.0f, now);
    peak_update(&s_pk_cor, fabsf(s_lat), now);

    char b1[8], b2[8], b3[8];
    fmt_g(b1, sizeof(b1), total);
    lv_label_set_text(s_total_lbl, b1);
    ui_ring_set(&s_ring, total / G_RING_MAX);
    fmt_g(b1, sizeof(b1), s_lat);
    lv_label_set_text(s_lat_lbl, b1);
    fmt_g(b1, sizeof(b1), s_lon);
    lv_label_set_text(s_lon_lbl, b1);
    fmt_g(b1, sizeof(b1), s_pk_acc.val);
    fmt_g(b2, sizeof(b2), s_pk_brk.val);
    fmt_g(b3, sizeof(b3), s_pk_cor.val);
    lv_label_set_text_fmt(s_peak_lbl, "#%06lX ACC# %s     #%06lX BRK# %s     #%06lX COR# %s", (unsigned long)UI_BLUE, b1, (unsigned long)UI_BLUE, b2, (unsigned long)UI_BLUE, b3);
}

void ui_gforce_get(float *lat, float *lon)
{
    *lat = s_lat;
    *lon = s_lon;
}

lv_obj_t *ui_gforce_create(void)
{
    lv_obj_t *scr = ui_screen();

    /* Vanjski luk: ukupni g (crveno od 1,0 g) */
    ui_ring_std(&s_ring, scr, 1.0f / G_RING_MAX);

    /* Krizni presjek i prstenovi 0,5 g i 1,0 g */
    lv_obj_t *h = lv_obj_create(scr);
    lv_obj_remove_style_all(h);
    lv_obj_set_size(h, 2 * R_1G, 1);
    lv_obj_set_style_bg_color(h, lv_color_hex(UI_LINE), 0);
    lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
    lv_obj_align(h, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *v = lv_obj_create(scr);
    lv_obj_remove_style_all(v);
    lv_obj_set_size(v, 1, 2 * R_1G);
    lv_obj_set_style_bg_color(v, lv_color_hex(UI_LINE), 0);
    lv_obj_set_style_bg_opa(v, LV_OPA_COVER, 0);
    lv_obj_align(v, LV_ALIGN_CENTER, 0, 0);
    circle_make(scr, R_1G, UI_LINE, 2, false);
    circle_make(scr, 2 * R_1G, UI_BLUE_DEEP, 2, false);
    ui_label(scr, &font_txt, UI_DIM, "0.5", R_1G / 2 + 16, -11);
    ui_label(scr, &font_txt, UI_DIM, "1.0", R_1G + 16, -11);

    /* Tekst */
    ui_title(scr, IC_TARGET, "G-FORCE");
    s_total_lbl = ui_label(scr, &font_num_m, UI_TEXT, "CAL", 0, -88);
    s_lat_lbl = ui_stat(scr, -74, 86, IC_SWAP, "LAT");
    s_lon_lbl = ui_stat(scr, 74, 86, IC_SWAP_V, "LONG");
    s_peak_lbl = ui_label(scr, &font_txt, UI_SUB, "", 0, 172);
    lv_label_set_recolor(s_peak_lbl, true);

    /* Trag (plavi) i kuglica (crvena sa sjajem), kuglica zadnja da je iznad traga */
    for (int i = 0; i < TRAIL_N; i++) {
        s_trail[i] = circle_make(scr, BALL_D / 2, UI_BLUE, 0, true);
        lv_obj_set_style_bg_opa(s_trail[i], LV_OPA_TRANSP, 0);
    }
    s_halo = circle_make(scr, BALL_D + 18, UI_RED, 0, true);
    lv_obj_set_style_bg_opa(s_halo, LV_OPA_20, 0);
    s_ball = circle_make(scr, BALL_D, UI_RED, 0, true);
    lv_obj_set_style_border_color(s_ball, lv_color_hex(UI_TEXT), 0);
    lv_obj_set_style_border_width(s_ball, 2, 0);

    /* Senzor pokreta */
    esp_err_t err = qmi8658_init(&s_imu, bsp_i2c_get_handle(), QMI8658_ADDRESS_HIGH);
    if (err == ESP_OK) {
        qmi8658_set_accel_range(&s_imu, QMI8658_ACCEL_RANGE_8G);
        qmi8658_set_accel_odr(&s_imu, QMI8658_ACCEL_ODR_500HZ);
        qmi8658_set_accel_unit_mps2(&s_imu, true);
        qmi8658_write_register(&s_imu, QMI8658_CTRL5, 0x03);
        s_imu_ok = true;
#ifdef ESP_PLATFORM
        xTaskCreateWithCaps(imu_task, "imu", 3072, NULL, 4, NULL, MALLOC_CAP_SPIRAM);
#endif
    } else {
        ESP_LOGW(TAG, "QMI8658 nije pronaden (%s)", esp_err_to_name(err));
        lv_label_set_text(s_total_lbl, "IMU ?");
    }

    lv_timer_create(gforce_update, UPDATE_MS, NULL);
    return scr;
}
