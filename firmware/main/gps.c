#include "gps.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "driver/uart.h"
#include <stdio.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "bsp/esp-bsp.h"
#include "rtc_pcf85063.h"

#include <sys/time.h>
#include <time.h>

static const char *TAG = "gps";

#define ADDR_W     0x50
#define ADDR_R     0x54
#define I2C_HZ     100000      /* kao sluzbeni Waveshare primjer za LC76G */
#define MAX_READ   256         /* najvise po jednom citanju (~25 ms sabirnice) */
#define PERIOD_MS  400

volatile gps_t g_gps;
char g_gps_diag[72] = "starting";

/* LC76G je na -G plocici na I2C (GPIO14/15); UART (GPIO17/18) ovisi o
 * ugradjenim otpornicima R15/R16 pa se slusa i on: sto prvo progovori.
 * GPIO17 je zauzet za CAN (RX), pa GPS UART samo slusa (GPIO18). */
#define GPS_UART      UART_NUM_1
#define GPS_UART_RX   18

static i2c_master_dev_handle_t s_w, s_r;
typedef struct {
    char line[128];
    int len;
} parser_t;
static parser_t s_pi, s_pu;
static uint32_t s_valid;   /* broj ispravnih NMEA recenica */
static uint32_t s_valid_uart;
static bool s_uart_ok;
static uint32_t s_uart_bytes;   /* koliko je bajtova stiglo na UART (dijagnostika) */

/* ---------- Tocno vrijeme sa satelita ---------- */

/* Broj dana od 1.1.1970. (bez ovisnosti o vremenskoj zoni) */
static int64_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int dd(const char *p)
{
    return (p[0] - '0') * 10 + (p[1] - '0');
}

/* RMC: hhmmss(.sss) i ddmmyy u UTC. Sat se ispravlja ako odstupa vise od 2 s. */
static void sync_clock(const char *hms, const char *dmy)
{
    if (strlen(hms) < 6 || strlen(dmy) != 6) {
        return;
    }
    for (int i = 0; i < 6; i++) {
        if (hms[i] < '0' || hms[i] > '9' || dmy[i] < '0' || dmy[i] > '9') {
            return;
        }
    }
    const int year = 2000 + dd(dmy + 4);
    if (year < 2024) {
        return; /* modul jos nema pravi datum */
    }
    const time_t utc = (time_t)(days_from_civil(year, dd(dmy + 2), dd(dmy)) * 86400
                                + dd(hms) * 3600 + dd(hms + 2) * 60 + dd(hms + 4));
    const time_t now = time(NULL);
    const time_t diff = utc > now ? utc - now : now - utc;
    if (diff <= 2) {
        return;
    }
    struct timeval tv = { .tv_sec = utc, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    pcf_rtc_write(utc);
    ESP_LOGI(TAG, "Sat ispravljen s GPS-a (razlika %lld s)", (long long)diff);
}

/* ---------- NMEA ---------- */

static double nmea_deg(const char *f, const char *hemi)
{
    if (!f || !*f) {
        return NAN;
    }
    const double v = atof(f);
    const int deg = (int)(v / 100);
    double d = deg + (v - deg * 100) / 60.0;
    if (hemi && (*hemi == 'S' || *hemi == 'W')) {
        d = -d;
    }
    return d;
}

static int split(char *s, char **f, int max)
{
    int n = 0;
    f[n++] = s;
    for (char *p = s; *p && n < max; p++) {
        if (*p == ',' || *p == '*') {
            *p = 0;
            f[n++] = p + 1;
        }
    }
    return n;
}

static bool checksum_ok(const char *s)
{
    const char *star = strchr(s, '*');
    if (!star || s[0] != '$') {
        return false;
    }
    uint8_t c = 0;
    for (const char *p = s + 1; p < star; p++) {
        c ^= (uint8_t)*p;
    }
    return (uint8_t)strtol(star + 1, NULL, 16) == c;
}

static void nmea_line(char *s)
{
    if (!checksum_ok(s)) {
        return;
    }
    s_valid++;
    char *f[24];
    const int n = split(s, f, 24);
    if (n < 2 || strlen(f[0]) < 6) {
        return;
    }
    const char *type = f[0] + 3; /* $GNRMC -> RMC */
    if (!strncmp(type, "RMC", 3) && n >= 10) {
        const bool valid = f[2][0] == 'A';
        if (valid) {
            const double lat = nmea_deg(f[3], f[4]);
            const double lon = nmea_deg(f[5], f[6]);
            if (!isnan(lat) && !isnan(lon)) {
                g_gps.lat = lat;
                g_gps.lon = lon;
            }
            g_gps.speed_kmh = (float)(atof(f[7]) * 1.852);
            if (f[8][0] && g_gps.speed_kmh > 3.0f) {
                g_gps.course = (float)atof(f[8]); /* u mirovanju smjer ne vrijedi */
            }
            g_gps.updated_ms = (uint32_t)(esp_timer_get_time() / 1000);
            sync_clock(f[1], f[9]);
        }
        g_gps.fix = valid;
    } else if (!strncmp(type, "GGA", 3) && n >= 8) {
        g_gps.sats = atoi(f[7]);
        if (n >= 10 && f[9][0]) {
            g_gps.alt_m = (float)atof(f[9]);
        }
    }
}

static void feed(parser_t *p, const uint8_t *d, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        const char c = (char)d[i];
        if (c == '$') {
            p->len = 0;
        }
        if (c == '\r' || c == '\n') {
            if (p->len > 6) {
                p->line[p->len] = 0;
                nmea_line(p->line);
            }
            p->len = 0;
            continue;
        }
        if (p->len < (int)sizeof(p->line) - 1) {
            p->line[p->len++] = c;
        }
    }
}

/* ---------- LC76G I2C (prema Waveshare primjeru) ---------- */

static i2c_master_bus_handle_t s_bus;

static const char *s_step = "-";   /* koji korak protokola je zadnji pao */

static esp_err_t read_chunk(uint8_t *buf, uint32_t *out_len)
{
    *out_len = 0;
    s_step = "probe";
    /* probe ne zaglavi na NACK-u: ako modul ne odgovara, ne saljemo upit */
    if (i2c_master_probe(s_bus, ADDR_W, 50) != ESP_OK) {
        return ESP_ERR_NOT_FOUND;
    }
    static const uint8_t q_len[] = {0x08, 0x00, 0x51, 0xAA, 0x04, 0x00, 0x00, 0x00};
    uint8_t lenb[4] = {0};
    s_step = "cmd";
    esp_err_t e = i2c_master_transmit(s_w, q_len, sizeof(q_len), 300);
    if (e != ESP_OK) {
        return e;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    s_step = "len";
    e = i2c_master_receive(s_r, lenb, 4, 300);
    if (e != ESP_OK) {
        return e;
    }
    uint32_t len = lenb[0] | (lenb[1] << 8) | (lenb[2] << 16) | ((uint32_t)lenb[3] << 24);
    *out_len = 0;
    if (len > 8192) {
        return ESP_ERR_INVALID_RESPONSE; /* besmislena duljina: modul nije spreman ili nije LC76G */
    }
    if (len == 0) {
        return ESP_OK;
    }
    if (len > MAX_READ) {
        len = MAX_READ;         /* ostatak ostaje u modulu za sljedece citanje */
    }
    uint8_t q_data[8] = {0x00, 0x20, 0x51, 0xAA};
    memcpy(q_data + 4, &len, 4);
    vTaskDelay(pdMS_TO_TICKS(100));
    s_step = "req";
    e = i2c_master_transmit(s_w, q_data, sizeof(q_data), 300);
    if (e != ESP_OK) {
        return e;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    s_step = "data";
    e = i2c_master_receive(s_r, buf, len, 400);  /* 256 B na 100 kHz = ~25 ms */
    if (e == ESP_OK) {
        *out_len = len;
    }
    return e;
}

static void gps_reset_pulse(void)
{
    esp_io_expander_handle_t ex = bsp_io_expander_init();
    if (!ex) {
        return;
    }
    /* EXIO7 ide ravno na RESET_N modula (aktivno nisko) */
    esp_io_expander_set_dir(ex, IO_EXPANDER_PIN_NUM_7, IO_EXPANDER_OUTPUT);
    esp_io_expander_set_level(ex, IO_EXPANDER_PIN_NUM_7, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_io_expander_set_level(ex, IO_EXPANDER_PIN_NUM_7, 1);
}

/* UART se pokrece tek ako I2C ne odgovara (nakon paljenja zaslona, da ne
 * uzima internu RAM dok se zaslon pali) */
static void uart_try_start(void)
{
    static bool tried;
    if (tried) {
        return;
    }
    tried = true;
    const uart_config_t uc = {
        .baud_rate = 115200, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT,
    };
    s_uart_ok = uart_driver_install(GPS_UART, 512, 0, 0, NULL, 0) == ESP_OK
                && uart_param_config(GPS_UART, &uc) == ESP_OK
                && uart_set_pin(GPS_UART, UART_PIN_NO_CHANGE, GPS_UART_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK;
    if (!s_uart_ok) {
        ESP_LOGW(TAG, "GPS UART nije pokrenut");
    }
}

static void uart_poll(uint8_t *buf)
{
    if (!s_uart_ok) {
        return;
    }
    for (int k = 0; k < 4; k++) {
        const int n = uart_read_bytes(GPS_UART, buf, MAX_READ, 0);
        if (n <= 0) {
            break;
        }
        const uint32_t before = s_valid;
        s_uart_bytes += (uint32_t)n;
        feed(&s_pu, buf, (size_t)n);
        s_valid_uart += s_valid - before;
    }
}

static char s_scan[64];

/* Tko je na I2C sabirnici (za dijagnostiku u aplikaciji) */
static void bus_scan(void)
{
    int n = 0;
    s_scan[0] = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(s_bus, a, 50) == ESP_OK && n < (int)sizeof(s_scan) - 3) {
            n += snprintf(s_scan + n, sizeof(s_scan) - n, "%02x", a);
        }
    }
    ESP_LOGI(TAG, "I2C: %s", s_scan);
}

static void gps_task(void *arg)
{
    (void)arg;
    uint8_t *buf = malloc(MAX_READ);
    int fails = 0;
    uint32_t last_ok_ms = 0;
    /* GPS se ne dira dok traje animacija paljenja: sabirnica je tada samo za zaslon */
    vTaskDelay(pdMS_TO_TICKS(5000));
    bus_scan();
    uart_try_start();   /* UART odmah: na nekim plocicama je GPS samo na UART-u */
    if (!buf) {
        snprintf(g_gps_diag, sizeof(g_gps_diag), "no memory");
        vTaskDelete(NULL);
        return;
    }
    for (;;) {
        const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        esp_err_t err = ESP_OK;
        uint32_t got = 0;
        /* najvise 4 komada (1 KB) po krugu, izmedju sabirnica slobodna */
        for (int k = 0; k < 4; k++) {
            uint32_t len = 0;
            err = read_chunk(buf, &len);
            if (err != ESP_OK) {
                break;
            }
            if (len) {
                feed(&s_pi, buf, len);
                got += len;
            }
            if (len < MAX_READ) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        uart_poll(buf);

        const bool i2c_ok = err == ESP_OK;
        if (i2c_ok || s_valid_uart) {
            last_ok_ms = now;
            fails = 0;
            if (!g_gps.present) {
                ESP_LOGI(TAG, "GPS modul odgovara (%s)", i2c_ok ? "I2C" : "UART");
            }
            g_gps.present = true;      /* modul je tu; fix dolazi kad uhvati satelite */
            snprintf(g_gps_diag, sizeof(g_gps_diag), "%s ok, %lu NMEA", i2c_ok ? "I2C" : "UART",
                     (unsigned long)s_valid);
            s_valid_uart = 0;
        } else {
            fails++;
            const char *en = err == ESP_ERR_INVALID_STATE ? "NACK" : err == ESP_ERR_TIMEOUT ? "TIMEOUT"
                             : err == ESP_ERR_NOT_FOUND ? "absent" : esp_err_to_name(err);
            snprintf(g_gps_diag, sizeof(g_gps_diag), "%s@%s x%d u%lu|%s", en, s_step, fails,
                     (unsigned long)s_uart_bytes, s_scan);
            if (fails % 10 == 0) {
                i2c_master_bus_reset(s_bus);   /* ako je modul ostavio sabirnicu u losem stanju */
            }
            if (fails == 1 || fails % 20 == 0) {
                ESP_LOGW(TAG, "GPS ne odgovara: %s", g_gps_diag);
            }
            if (now - last_ok_ms > 3000) {
                g_gps.present = false;
                g_gps.fix = false;
            }
            if (fails % 15 == 0) {
                gps_reset_pulse();      /* modul zaglavio: probudi ga */
                vTaskDelay(pdMS_TO_TICKS(1500));
            } else {
                vTaskDelay(pdMS_TO_TICKS(fails > 30 ? 3000 : 600));
            }
            continue;
        }
        (void)got;
        /* fix je star ako 5 s nema ispravne RMC recenice */
        if (g_gps.fix && now - g_gps.updated_ms > 5000) {
            g_gps.fix = false;
        }
        vTaskDelay(pdMS_TO_TICKS(PERIOD_MS));
    }
}

void gps_start(void)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus) {
        snprintf(g_gps_diag, sizeof(g_gps_diag), "no I2C bus");
        return;
    }
    s_bus = bus;
    gps_reset_pulse();
    ESP_LOGI(TAG, "GPS reset pusten (TCA9554 P7)");
    /* LC76G drzi SCL (clock stretching) dok priprema podatke: zadani timeout
     * novog I2C drivera je prekratak, stari driver (i Waveshare primjer) koristi najdulji. */
    const i2c_device_config_t cw = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_W,
                                    .scl_speed_hz = I2C_HZ, .scl_wait_us = 20000};
    const i2c_device_config_t cr = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_R,
                                    .scl_speed_hz = I2C_HZ, .scl_wait_us = 20000};
    if (i2c_master_bus_add_device(bus, &cw, &s_w) != ESP_OK || i2c_master_bus_add_device(bus, &cr, &s_r) != ESP_OK) {
        snprintf(g_gps_diag, sizeof(g_gps_diag), "I2C add failed");
        ESP_LOGW(TAG, "I2C uredaji nisu dodani");
        return;
    }
    /* stog u PSRAM-u: interna memorija ostaje za zaslon i Bluetooth; ako ne ide, interni */
    if (xTaskCreateWithCaps(gps_task, "gps", 4096, NULL, 2, NULL, MALLOC_CAP_SPIRAM) != pdPASS
        && xTaskCreate(gps_task, "gps", 4096, NULL, 2, NULL) != pdPASS) {
        snprintf(g_gps_diag, sizeof(g_gps_diag), "task failed");
        ESP_LOGE(TAG, "GPS nit nije pokrenuta");
    }
}
