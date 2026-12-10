/* OBD-II preko CAN-a (ISO 15765-4, 11-bit, 500 kbit/s) na OBD utičnici.
 *
 * Spajanje (3,3 V CAN modul, npr. SN65HVD230):
 *   modul TX -> GPIO16 (ESP salje), modul RX -> GPIO17 (ESP prima), 3.3V, GND
 *   CANH -> OBD pin 6, CANL -> OBD pin 14, masa OBD pin 4/5
 *   kratkospojnik 120R na modulu SKINUTI (sabirnica u autu je vec zakljucena)
 *
 * Zaslon samo PITA (mode 01 / 03 / 07 / 04) - nista ne mijenja u autu osim
 * kad korisnik u aplikaciji sam zatrazi brisanje gresaka.
 */
#include "obd.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "driver/twai.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include "settings.h"
#include "vdata.h"

static const char *TAG = "obd";

#define OBD_TX_GPIO 16
#define OBD_RX_GPIO 17
#define ID_FUNC     0x7DF   /* upit svim jedinicama */
#define ID_ECU_REQ  0x7E0   /* motor (za flow control) */
#define ID_ECU_RSP  0x7E8

obd_state_t g_obd;
static volatile bool s_dtc_read_req, s_dtc_clear_req;
static uint32_t s_supported[8];   /* bitmape podrzanih PID-ova 0x01-0x100 */
static bool s_oil_pid;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool supported(uint8_t pid)
{
    if (pid == 0) {
        return true;
    }
    const int i = (pid - 1) / 32, b = 31 - (pid - 1) % 32;
    return (s_supported[i] >> b) & 1;
}

static void flush_rx(void)
{
    twai_message_t m;
    while (twai_receive(&m, 0) == ESP_OK) {
    }
}

static bool send(uint32_t id, const uint8_t *d, int n)
{
    twai_message_t m = { 0 };
    m.identifier = id;
    m.data_length_code = 8;
    memset(m.data, 0x55, 8);   /* punjenje kao kod dijagnostickih uredaja */
    memcpy(m.data, d, n);
    return twai_transmit(&m, pdMS_TO_TICKS(20)) == ESP_OK;
}

static bool send_raw(uint32_t id, const uint8_t *d, int n)
{
    twai_message_t m = { 0 };
    m.identifier = id;
    m.data_length_code = n;
    memcpy(m.data, d, n);
    return twai_transmit(&m, pdMS_TO_TICKS(20)) == ESP_OK;
}

static bool recv_id(uint32_t id, twai_message_t *out, uint32_t timeout_ms)
{
    const uint32_t end = now_ms() + timeout_ms;
    while ((int32_t)(end - now_ms()) > 0) {
        if (twai_receive(out, pdMS_TO_TICKS(5)) == ESP_OK && !out->extd && out->identifier == id) {
            g_obd.frames++;
            return true;
        }
    }
    return false;
}

/* Ceka odgovor motora (0x7E8; ako motor sutira, prihvaca prvi 0x7E8-0x7EF). */
static bool recv(twai_message_t *out, uint32_t timeout_ms)
{
    const uint32_t end = now_ms() + timeout_ms;
    while ((int32_t)(end - now_ms()) > 0) {
        twai_message_t m;
        if (twai_receive(&m, pdMS_TO_TICKS(5)) != ESP_OK) {
            continue;
        }
        if (m.extd || m.rtr || m.identifier < 0x7E8 || m.identifier > 0x7EF) {
            continue;
        }
        *out = m;
        g_obd.frames++;
        return true;
    }
    return false;
}

/* Mode 01 jedan PID. Vraca broj bajtova podataka (A,B,C,D) ili -1. */
static int query01(uint8_t pid, uint8_t *val)
{
    flush_rx();
    const uint8_t req[3] = { 0x02, 0x01, pid };
    if (!send(ID_FUNC, req, 3)) {
        return -1;
    }
    twai_message_t m;
    const uint32_t end = now_ms() + 60;
    while ((int32_t)(end - now_ms()) > 0) {
        if (!recv(&m, 60)) {
            break;
        }
        const uint8_t len = m.data[0] & 0x0F;
        if ((m.data[0] >> 4) == 0 && len >= 2 && m.data[1] == 0x41 && m.data[2] == pid) {
            const int n = len - 2;
            memcpy(val, &m.data[3], n > 4 ? 4 : n);
            g_obd.last_ok_ms = now_ms();
            return n;
        }
    }
    return -1;
}

/* ISO-TP prijem (vise okvira) za mode 03/07: odgovor u buf, vraca duljinu ili -1. */
static int isotp_request(uint8_t mode, uint8_t *buf, int cap)
{
    flush_rx();
    const uint8_t req[2] = { 0x01, mode };
    if (!send(ID_FUNC, req, 2)) {
        return -1;
    }
    twai_message_t m;
    if (!recv(&m, 200)) {
        return -1;
    }
    const uint32_t rsp_id = m.identifier;
    const uint32_t req_id = rsp_id - 8;
    const uint8_t pci = m.data[0] >> 4;
    if (pci == 0) {
        const int n = m.data[0] & 0x0F;
        memcpy(buf, &m.data[1], n > cap ? cap : n);
        return n > cap ? cap : n;
    }
    if (pci != 1) {
        return -1;
    }
    int total = ((m.data[0] & 0x0F) << 8) | m.data[1];
    if (total > cap) {
        total = cap;
    }
    int got = 6 > total ? total : 6;
    memcpy(buf, &m.data[2], got);
    const uint8_t fc[3] = { 0x30, 0x00, 0x00 };   /* salji sve, bez pauze */
    send(req_id, fc, 3);
    uint8_t sn = 1;
    while (got < total) {
        if (!recv(&m, 200)) {
            return got;
        }
        if (m.identifier != rsp_id || (m.data[0] >> 4) != 2 || (m.data[0] & 0x0F) != (sn & 0x0F)) {
            continue;
        }
        const int n = total - got > 7 ? 7 : total - got;
        memcpy(&buf[got], &m.data[1], n);
        got += n;
        sn++;
    }
    return got;
}

static void dtc_decode(const uint8_t *d, int n, uint8_t mode)
{
    /* odgovor: 0x43 (ili 0x47), [broj], parovi bajtova */
    if (n < 1 || d[0] != (uint8_t)(mode + 0x40)) {
        return;
    }
    int i = 1;
    if ((n - 1) % 2 == 1) {
        i = 2;   /* CAN odgovor ima i broj gresaka */
    }
    for (; i + 1 < n && g_obd.dtc_n < OBD_MAX_DTC; i += 2) {
        const uint16_t c = (d[i] << 8) | d[i + 1];
        if (!c) {
            continue;
        }
        static const char L[4] = { 'P', 'C', 'B', 'U' };
        obd_dtc_t *t = &g_obd.dtc[g_obd.dtc_n++];
        snprintf(t->code, sizeof(t->code), "%c%01X%03X", L[c >> 14], (c >> 12) & 3, c & 0xFFF);
        t->pending = mode == 0x07;
    }
}

static void vag_scan(bool clear);

static void read_dtcs(bool vag)
{
    uint8_t b[128];
    g_obd.dtc_n = 0;
    int n = isotp_request(0x03, b, sizeof(b));
    if (n > 0) {
        dtc_decode(b, n, 0x03);
    }
    n = isotp_request(0x07, b, sizeof(b));
    if (n > 0) {
        dtc_decode(b, n, 0x07);
    }
    if (vag) {
        g_obd.dtc_busy = true;
        vag_scan(false);
        g_obd.vag_valid = true;
    }
    g_obd.dtc_busy = false;
    g_obd.dtc_read_ms = now_ms();
    g_obd.dtc_valid = true;
    ESP_LOGI(TAG, "Greske: %d", g_obd.dtc_n);
}

static void clear_dtcs(void)
{
    g_obd.dtc_busy = true;
    flush_rx();
    const uint8_t req[2] = { 0x01, 0x04 };
    send(ID_FUNC, req, 2);
    twai_message_t m;
    recv(&m, 300);
    vTaskDelay(pdMS_TO_TICKS(300));
    vag_scan(true);
    read_dtcs(true);
}


/* ================= VAG TP2.0 + KWP2000: memorija gresaka svih modula =================
 * Isto sto VCDS cita (ne samo OBD greske ispusnih plinova). Samo citanje; brisanje
 * samo na zahtjev iz aplikacije. */

typedef struct {
    uint32_t tx, rx;      /* mi saljemo na tx, modul salje na rx */
    uint8_t seq;          /* nas redni broj paketa */
} tp_t;

static const struct {
    uint8_t addr;
} VAG_MODS[] = {
    { 0x01 }, { 0x02 }, { 0x03 }, { 0x08 }, { 0x09 }, { 0x15 }, { 0x16 }, { 0x17 }, { 0x19 },
    { 0x25 }, { 0x42 }, { 0x44 }, { 0x46 }, { 0x52 }, { 0x53 }, { 0x55 }, { 0x56 }, { 0x5F }, { 0x62 }, { 0x77 },
};

static bool tp_open(uint8_t mod, tp_t *t)
{
    flush_rx();
    const uint8_t req[7] = { mod, 0xC0, 0x00, 0x10, 0x00, 0x03, 0x01 };
    if (!send_raw(0x200, req, 7)) {
        return false;
    }
    twai_message_t m;
    if (!recv_id(0x200 + mod, &m, 120) || m.data[1] != 0xD0) {
        return false;
    }
    t->rx = m.data[2] | ((m.data[3] & 0x07) << 8);
    t->tx = m.data[4] | ((m.data[5] & 0x07) << 8);
    t->seq = 0;
    const uint8_t par[6] = { 0xA0, 0x0F, 0x8A, 0xFF, 0x32, 0xFF };
    if (!send_raw(t->tx, par, 6)) {
        return false;
    }
    return recv_id(t->rx, &m, 200) && m.data[0] == 0xA1;
}

static void tp_close(tp_t *t)
{
    const uint8_t a8 = 0xA8;
    send_raw(t->tx, &a8, 1);
    twai_message_t m;
    recv_id(t->rx, &m, 60);
}

/* Posalji KWP zahtjev (do 5 B) i primi odgovor (moze biti vise paketa). Vraca duljinu ili -1. */
static int tp_kwp(tp_t *t, const uint8_t *req, int n, uint8_t *out, int cap)
{
    uint8_t f[8] = { (uint8_t)(0x10 | (t->seq & 0x0F)), 0x00, (uint8_t)n };
    memcpy(&f[3], req, n);
    if (!send_raw(t->tx, f, 3 + n)) {
        return -1;
    }
    t->seq = (t->seq + 1) & 0x0F;
    twai_message_t m;
    int len = -1, got = 0;
    uint32_t deadline = now_ms() + 1500;
    while ((int32_t)(deadline - now_ms()) > 0) {
        if (!recv_id(t->rx, &m, 100)) {
            continue;
        }
        const uint8_t op = m.data[0] >> 4;
        if (op == 0x0B || op == 0x09) {
            continue;                       /* potvrda naseg paketa */
        }
        if (op == 0x0A) {
            if (m.data[0] == 0xA8) {
                return -1;                  /* modul zatvorio kanal */
            }
            continue;
        }
        if (op > 3) {
            continue;
        }
        int i = 1;
        if (len < 0) {                      /* prvi paket poruke: duljina */
            len = ((m.data[1] & 0x7F) << 8) | m.data[2];
            i = 3;
            got = 0;
        }
        for (; i < m.data_length_code && got < len; i++) {
            if (got < cap) {
                out[got] = m.data[i];
            }
            got++;
        }
        if (op == 0 || op == 1) {           /* modul ceka potvrdu */
            const uint8_t ack = (uint8_t)(0xB0 | (((m.data[0] & 0x0F) + 1) & 0x0F));
            send_raw(t->tx, &ack, 1);
        }
        if (got >= len) {
            /* "odgovor slijedi" (7F xx 78): cekaj pravi odgovor */
            if (len >= 3 && out[0] == 0x7F && out[2] == 0x78) {
                len = -1;
                deadline = now_ms() + 3000;
                continue;
            }
            return got > cap ? cap : got;
        }
    }
    return -1;
}

static void vag_scan(bool clear)
{
    g_obd.vag_n = 0;
    g_obd.vag_mods = 0;
    for (size_t k = 0; k < sizeof(VAG_MODS) / sizeof(VAG_MODS[0]); k++) {
        const uint8_t mod = VAG_MODS[k].addr;
        tp_t t;
        if (!tp_open(mod, &t)) {
            continue;
        }
        g_obd.vag_mods++;
        uint8_t r[96];
        static const uint8_t sess[2] = { 0x10, 0x89 };
        tp_kwp(&t, sess, 2, r, sizeof(r));
        if (clear) {
            static const uint8_t clr[3] = { 0x14, 0xFF, 0x00 };
            tp_kwp(&t, clr, 3, r, sizeof(r));
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        static const uint8_t rd[4] = { 0x18, 0x02, 0xFF, 0x00 };
        const int n = tp_kwp(&t, rd, 4, r, sizeof(r));
        if (n >= 2 && r[0] == 0x58) {
            for (int i = 2; i + 2 < n && g_obd.vag_n < OBD_MAX_VAG; i += 3) {
                const uint16_t code = (r[i] << 8) | r[i + 1];
                if (code == 0xFFFF || code == 0) {
                    continue;
                }
                obd_vag_t *v = &g_obd.vag[g_obd.vag_n++];
                v->mod = mod;
                v->code = code;
                v->status = r[i + 2];
            }
        }
        tp_close(&t);
        ESP_LOGI(TAG, "Modul %02X: %d B odgovora", mod, n);
    }
    ESP_LOGI(TAG, "VAG: %d modula, %d gresaka", g_obd.vag_mods, g_obd.vag_n);
}

/* Brzina u prijenosu: km/h na 1000 o/min (TT 8J 3.2, priblizno) */
static int gear_from(float rpm, float kmh)
{
    if (rpm < 600 || kmh < 4) {
        return 0;
    }
    static const float R[6] = { 7.6f, 12.6f, 18.6f, 24.6f, 30.8f, 37.0f };
    const float v = kmh / rpm * 1000.0f;
    int best = 0;
    float bd = 1e9f;
    for (int i = 0; i < 6; i++) {
        const float d = fabsf(v - R[i]) / R[i];
        if (d < bd) {
            bd = d;
            best = i + 1;
        }
    }
    return bd < 0.12f ? best : g_vdata.gear;   /* kvacilo / prazni hod: zadrzi zadnju */
}

static void apply(uint8_t pid, const uint8_t *v, int n)
{
    vdata_t *d = &g_vdata;
    const float A = v[0], B = n > 1 ? v[1] : 0;
    switch (pid) {
    case 0x04: d->load_pct = A * 100.0f / 255.0f; break;
    case 0x05: d->coolant_c = A - 40.0f; if (!s_oil_pid) { d->oil_c = d->coolant_c; } break;
    case 0x06: d->stft_pct = (A - 128.0f) * 100.0f / 128.0f; break;
    case 0x07: d->ltft_pct = (A - 128.0f) * 100.0f / 128.0f; break;
    case 0x0B: d->map_kpa = A; break;
    case 0x0C: d->rpm = (A * 256.0f + B) / 4.0f; break;
    case 0x0D: d->speed_kmh = A; break;
    case 0x0E: d->ign_deg = A / 2.0f - 64.0f; break;
    case 0x0F: d->intake_c = A - 40.0f; break;
    case 0x10: d->maf_gs = (A * 256.0f + B) / 100.0f; break;
    case 0x11: d->throttle_pct = A * 100.0f / 255.0f; break;
    case 0x24: case 0x34: d->lambda = (A * 256.0f + B) * 2.0f / 65536.0f; break;
    case 0x33: d->baro_kpa = A; break;
    case 0x3C: d->cat_c = (A * 256.0f + B) / 10.0f - 40.0f; break;
    case 0x42: d->battery_v = (A * 256.0f + B) / 1000.0f; break;
    case 0x44: d->lambda_target = (A * 256.0f + B) * 2.0f / 65536.0f; break;
    case 0x49: d->pedal_pct = A * 100.0f / 255.0f; break;
    case 0x5C: d->oil_c = A - 40.0f; break;
    default: break;
    }
}

static void obd_task(void *arg)
{
    (void)arg;
    /* brzi PID-ovi svaki krug, spori po jedan svaki krug (rotacija) */
    static const uint8_t FAST[] = { 0x0C, 0x0D, 0x11, 0x04, 0x49 };
    static const uint8_t SLOW[] = { 0x05, 0x0F, 0x0B, 0x0E, 0x10, 0x06, 0x07, 0x42, 0x33, 0x44, 0x24, 0x34, 0x3C, 0x5C };
    int slow_i = 0;
    bool have_map = false;
    uint32_t last_probe = 0;
    vTaskDelay(pdMS_TO_TICKS(3000));

    for (;;) {
        const uint32_t now = now_ms();
        const bool live = g_obd.last_ok_ms && now - g_obd.last_ok_ms < 3000;

        /* auto spojen / odspojen: pravi podaci imaju prednost pred demom */
        if (live != g_obd.connected) {
            g_obd.connected = live;
            g_vdata.demo = live ? false : g_settings.demo;
            ESP_LOGI(TAG, "%s", live ? "Auto spojen (OBD odgovara)" : "Nema odgovora s OBD-a");
            if (!live) {
                have_map = false;
            }
        }

        if (!have_map) {
            /* tko je tu i sto podrzava */
            if (now - last_probe < 2000) {
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }
            last_probe = now;
            uint8_t v[4];
            if (query01(0x00, v) == 4) {
                memset(s_supported, 0, sizeof(s_supported));
                s_supported[0] = (v[0] << 24) | (v[1] << 16) | (v[2] << 8) | v[3];
                for (int i = 1; i < 8 && (s_supported[i - 1] & 1); i++) {
                    if (query01((uint8_t)(i * 0x20), v) != 4) {
                        break;
                    }
                    s_supported[i] = (v[0] << 24) | (v[1] << 16) | (v[2] << 8) | v[3];
                }
                s_oil_pid = supported(0x5C);
                g_obd.oil_from_coolant = !s_oil_pid;
                have_map = true;
                ESP_LOGI(TAG, "PID 01-20 %08lx 21-40 %08lx 41-60 %08lx, ulje %s", (unsigned long)s_supported[0],
                         (unsigned long)s_supported[1], (unsigned long)s_supported[2], s_oil_pid ? "da" : "iz vode");
                read_dtcs(false);   /* kod spajanja samo brzo OBD citanje */
            } else {
                snprintf(g_obd.status, sizeof(g_obd.status), "no answer (ignition on?)");
            }
            continue;
        }
        snprintf(g_obd.status, sizeof(g_obd.status), "ok, %lu frames", (unsigned long)g_obd.frames);

        if (s_dtc_clear_req) {
            s_dtc_clear_req = false;
            clear_dtcs();
        }
        if (s_dtc_read_req) {
            s_dtc_read_req = false;
            read_dtcs(true);
        }

        uint8_t v[4];
        int fails = 0;
        for (size_t i = 0; i < sizeof(FAST); i++) {
            if (!supported(FAST[i])) {
                continue;
            }
            const int n = query01(FAST[i], v);
            if (n > 0) {
                apply(FAST[i], v, n);
            } else {
                fails++;
            }
        }
        for (int k = 0; k < (int)sizeof(SLOW); k++) {
            const uint8_t pid = SLOW[slow_i];
            slow_i = (slow_i + 1) % (int)sizeof(SLOW);
            if (!supported(pid)) {
                continue;
            }
            const int n = query01(pid, v);
            if (n > 0) {
                apply(pid, v, n);
            }
            break;
        }
        if (!supported(0x49)) {
            g_vdata.pedal_pct = g_vdata.throttle_pct;
        }
        g_vdata.gear = gear_from(g_vdata.rpm, g_vdata.speed_kmh);
        /* snaga iz protoka zraka (atmosferski benzinac ~ 1.25 KS po g/s), moment iz snage */
        if (g_vdata.rpm > 500) {
            const float kw = g_vdata.maf_gs * 0.92f;
            g_vdata.torque_nm = kw * 9549.0f / g_vdata.rpm;
        }
        if (fails > 3) {
            vTaskDelay(pdMS_TO_TICKS(200));
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void obd_start(void)
{
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(OBD_TX_GPIO, OBD_RX_GPIO, TWAI_MODE_NORMAL);
    g.rx_queue_len = 32;
    g.tx_queue_len = 4;
    const twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
    /* sve poruke: OBD (0x7E8..) i VAG TP2.0 (0x2xx / 0x3xx); dijagnosticki CAN je ionako tih */
    const twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (twai_driver_install(&g, &t, &f) != ESP_OK || twai_start() != ESP_OK) {
        snprintf(g_obd.status, sizeof(g_obd.status), "CAN driver failed");
        ESP_LOGE(TAG, "CAN se ne moze pokrenuti");
        return;
    }
    snprintf(g_obd.status, sizeof(g_obd.status), "waiting for car");
    if (xTaskCreateWithCaps(obd_task, "obd", 4096, NULL, 3, NULL, MALLOC_CAP_SPIRAM) != pdPASS
        && xTaskCreate(obd_task, "obd", 4096, NULL, 3, NULL) != pdPASS) {
        snprintf(g_obd.status, sizeof(g_obd.status), "task failed");
    }
    ESP_LOGI(TAG, "CAN pokrenut (TX GPIO%d, RX GPIO%d, 500 kbit/s)", OBD_TX_GPIO, OBD_RX_GPIO);
}

void obd_dtc_read(void)
{
    g_obd.dtc_busy = true;
    s_dtc_read_req = true;
}

void obd_dtc_clear(void)
{
    g_obd.dtc_busy = true;
    s_dtc_clear_req = true;
}
