/* Gasenje i budjenje zaslona na stalnom napajanju (12 V uvijek prisutno).
 *
 *  - Auto ugasen: OBD (motor) prestane odgovarati -> nakon N s odjava (GOODBYE)
 *    -> zaslon, GPS i CAN u mirovanje -> ESP u duboki san.
 *  - Budjenje: senzor pokreta (QMI8658, INT2 -> GPIO21) kad se otvore vrata,
 *    sjedne u auto ili upali motor. Zaslon tada (jos ugasen) do 75 s pita OBD
 *    je li kontakt upaljen; ako jest -> normalno paljenje s animacijom,
 *    ako nije -> natrag na spavanje.
 *  - Ako auto nikad nije odgovorio od paljenja (npr. zaslon na stolu preko USB-a),
 *    zaslon se nikad ne gasi sam.
 */
#include "power.h"

#include <string.h>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/twai.h"
#include "esp_io_expander.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "qmi8658.h"

#include "ble.h"
#include "disp.h"
#include "obd.h"
#include "pulls.h"
#include "settings.h"
#include "ui.h"

static const char *TAG = "power";

#define WAKE_GPIO       GPIO_NUM_21   /* QMI8658 INT2 */
#define WOM_MG          70            /* prag pokreta (mg) */
#define PROBE_S         75            /* koliko dugo nakon pokreta trazi upaljen kontakt */

/* QMI8658 registri */
#define R_CTRL1   0x02
#define R_CTRL2   0x03
#define R_CTRL7   0x08
#define R_CTRL9   0x0A
#define R_CAL1_L  0x0B
#define R_CAL1_H  0x0C
#define R_STATINT 0x2D
#define R_STATUS1 0x2F

extern qmi8658_dev_t *ui_gforce_imu_take(void);

static bool ctrl9(qmi8658_dev_t *d, uint8_t cmd)
{
    if (qmi8658_write_register(d, R_CTRL9, cmd) != ESP_OK) {
        return false;
    }
    uint8_t st = 0;
    for (int i = 0; i < 100; i++) {
        if (qmi8658_read_register(d, R_STATINT, &st, 1) == ESP_OK && (st & 0x80)) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    qmi8658_write_register(d, R_CTRL9, 0x00);   /* ACK */
    return (st & 0x80) != 0;
}

/* Wake on Motion na INT2 (pocetno 0, svaki pokret preokrene pin). */
static bool imu_wom_arm(qmi8658_dev_t *d)
{
    if (!d) {
        return false;
    }
    uint8_t c1 = 0;
    qmi8658_read_register(d, R_CTRL1, &c1, 1);
    qmi8658_write_register(d, R_CTRL7, 0x00);                 /* sve iskljuceno */
    qmi8658_write_register(d, R_CTRL2, 0x0D);                 /* 2 g, 21 Hz low power */
    qmi8658_write_register(d, R_CAL1_L, WOM_MG);
    qmi8658_write_register(d, R_CAL1_H, 0x40 | 0x08);         /* INT2, pocetno 0, 8 uzoraka mirovanja */
    const bool ok = ctrl9(d, 0x08);                           /* CTRL_CMD_WRITE_WOM_SETTING */
    qmi8658_write_register(d, R_CTRL1, (uint8_t)(c1 | 0x10)); /* INT2 izlaz ukljucen */
    qmi8658_write_register(d, R_CTRL7, 0x01);                 /* samo akcelerometar */
    uint8_t s1;
    qmi8658_read_register(d, R_STATUS1, &s1, 1);              /* obrisi staro stanje, pin na pocetno */
    ESP_LOGI(TAG, "WoM %s, INT2=%d", ok ? "ukljucen" : "CTRL9 bez potvrde", gpio_get_level(WAKE_GPIO));
    return ok;
}

static void gps_hold_reset(void)
{
    /* LC76G u resetu dok spavamo (EXIO7 nisko) - trosi najmanje; gps_start ga pusti */
    esp_io_expander_handle_t ex = bsp_io_expander_init();
    if (ex) {
        esp_io_expander_set_dir(ex, IO_EXPANDER_PIN_NUM_7, IO_EXPANDER_OUTPUT);
        esp_io_expander_set_level(ex, IO_EXPANDER_PIN_NUM_7, 0);
    }
}

static void go_sleep(qmi8658_dev_t *imu)
{
    gps_hold_reset();
    imu_wom_arm(imu);
    twai_stop();
    twai_driver_uninstall();
    /* pin mora biti RTC ulaz s povlacenjem prema dolje (INT2 je push-pull) */
    rtc_gpio_init(WAKE_GPIO);
    rtc_gpio_set_direction(WAKE_GPIO, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_en(WAKE_GPIO);
    rtc_gpio_pullup_dis(WAKE_GPIO);
    esp_sleep_enable_ext0_wakeup(WAKE_GPIO, 1);
    ESP_LOGI(TAG, "Laku noc - duboki san do pokreta");
    esp_deep_sleep_start();
}

/* ---------- budjenje: je li kontakt upaljen? ---------- */

static bool obd_probe_once(void)
{
    twai_message_t m = { 0 };
    m.identifier = 0x7DF;
    m.data_length_code = 8;
    const uint8_t req[8] = { 0x02, 0x01, 0x00, 0x55, 0x55, 0x55, 0x55, 0x55 };
    memcpy(m.data, req, 8);
    while (twai_receive(&m, 0) == ESP_OK) {
    }
    m.identifier = 0x7DF;
    m.data_length_code = 8;
    memcpy(m.data, req, 8);
    if (twai_transmit(&m, pdMS_TO_TICKS(50)) != ESP_OK) {
        return false;
    }
    const int64_t end = esp_timer_get_time() + 250000;
    while (esp_timer_get_time() < end) {
        twai_message_t r;
        if (twai_receive(&r, pdMS_TO_TICKS(20)) == ESP_OK && !r.extd && r.identifier >= 0x7E8 && r.identifier <= 0x7EF
            && r.data[1] == 0x41) {
            return true;
        }
    }
    return false;
}

void power_boot_check(void)
{
    const esp_sleep_wakeup_cause_t why = esp_sleep_get_wakeup_cause();
    if (why != ESP_SLEEP_WAKEUP_EXT0) {
        return;   /* prvo ukljucenje ili reset: normalno paljenje */
    }
    rtc_gpio_deinit(WAKE_GPIO);
    ESP_LOGI(TAG, "Budjenje pokretom - provjera kontakta (do %d s)", PROBE_S);

    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(16, 17, TWAI_MODE_NORMAL);
    g.rx_queue_len = 16;
    const twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
    const twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    bool on = false;
    if (twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK) {
        /* rjedje upiti (svake 2.5 s): ne budimo gateway bez potrebe */
        for (int i = 0; i < PROBE_S * 10 / 25 && !on; i++) {
            on = obd_probe_once();
            if (!on) {
                vTaskDelay(pdMS_TO_TICKS(2250));
            }
        }
        if (on) {
            twai_stop();
            twai_driver_uninstall();   /* obd_start ga ponovo pokrene */
        }
    }
    if (on) {
        ESP_LOGI(TAG, "Kontakt upaljen - palim zaslon");
        return;
    }
    /* nitko nije upalio auto: natrag na spavanje (IMU treba I2C) */
    bsp_i2c_init();
    static qmi8658_dev_t imu;
    qmi8658_dev_t *d = NULL;
    if (qmi8658_init(&imu, bsp_i2c_get_handle(), QMI8658_ADDRESS_HIGH) == ESP_OK) {
        d = &imu;
    }
    go_sleep(d);
}

/* ---------- u radu: auto ugasen -> odjava -> san ---------- */

static bool s_seen;          /* auto je barem jednom odgovorio */
static uint32_t s_off_ms;
static lv_obj_t *s_bye_scr;
static lv_obj_t *s_prev_scr;
static uint32_t s_bye_at;

static void sleep_task(void *arg)
{
    (void)arg;
    ui_ghost_save_now();
    qmi8658_dev_t *imu = ui_gforce_imu_take();
    bsp_display_lock(-1);
    disp_power_off();
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(100));
    go_sleep(imu);
}

static void power_tick(lv_timer_t *t)
{
    (void)t;
    if (g_obd.connected) {
        s_seen = true;
        s_off_ms = 0;
        if (s_bye_scr) {
            /* auto se ponovo upalio za vrijeme odjave: natrag */
            lv_screen_load(s_prev_scr);
            lv_obj_delete(s_bye_scr);
            s_bye_scr = NULL;
        }
        return;
    }
    if (!g_settings.auto_off || !s_seen) {
        return;
    }
    s_off_ms += 500;
    const uint32_t limit = (uint32_t)g_settings.off_delay_s * 1000u * (ble_connected() ? 4u : 1u);
    if (!s_bye_scr && s_off_ms >= limit) {
        ESP_LOGI(TAG, "Auto ugasen %u s - odjava", (unsigned)(s_off_ms / 1000));
        s_prev_scr = lv_screen_active();
        s_bye_scr = lv_obj_create(NULL);
        lv_obj_remove_flag(s_bye_scr, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(s_bye_scr, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_bye_scr, LV_OPA_COVER, 0);
        lv_screen_load(s_bye_scr);
        ui_outro_start(s_bye_scr);
        s_bye_at = lv_tick_get();
    }
    if (s_bye_scr && lv_tick_elaps(s_bye_at) >= UI_OUTRO_MS) {
        static bool started;
        if (!started) {
            started = true;
            xTaskCreate(sleep_task, "sleep", 4096, NULL, 5, NULL);
        }
    }
}

void power_start(void)
{
    lv_timer_create(power_tick, 500, NULL);
}
