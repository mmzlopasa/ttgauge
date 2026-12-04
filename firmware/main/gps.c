#include "gps.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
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

static i2c_master_dev_handle_t s_w, s_r;
static char s_line[128];
static int s_line_len;
static uint32_t s_valid;   /* broj ispravnih NMEA recenica */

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

static void feed(const uint8_t *d, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        const char c = (char)d[i];
        if (c == '$') {
            s_line_len = 0;
        }
        if (c == '\r' || c == '\n') {
            if (s_line_len > 6) {
                s_line[s_line_len] = 0;
                nmea_line(s_line);
            }
            s_line_len = 0;
            continue;
        }
        if (s_line_len < (int)sizeof(s_line) - 1) {
            s_line[s_line_len++] = c;
        }
    }
}

/* ---------- LC76G I2C (prema Waveshare primjeru) ---------- */

static esp_err_t read_chunk(uint8_t *buf, uint32_t *out_len)
{
    static const uint8_t q_len[] = {0x08, 0x00, 0x51, 0xAA, 0x04, 0x00, 0x00, 0x00};
    uint8_t lenb[4] = {0};
    esp_err_t e = i2c_master_transmit(s_w, q_len, sizeof(q_len), 50);
    if (e != ESP_OK) {
        return e;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    e = i2c_master_receive(s_r, lenb, 4, 50);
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
    e = i2c_master_transmit(s_w, q_data, sizeof(q_data), 50);
    if (e != ESP_OK) {
        return e;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    e = i2c_master_receive(s_r, buf, len, 100);  /* 256 B na 100 kHz = ~25 ms */
    if (e == ESP_OK) {
        *out_len = len;
    }
    return e;
}

static void gps_task(void *arg)
{
    (void)arg;
    uint8_t *buf = malloc(MAX_READ);
    int errors = 0;
    /* GPS se ne dira dok traje animacija paljenja: sabirnica je tada samo za zaslon */
    vTaskDelay(pdMS_TO_TICKS(6000));
    for (;;) {
        bool ok = true;
        uint32_t got = 0;
        /* najvise 4 komada (1 KB) po krugu, izmedju sabirnica slobodna */
        for (int k = 0; k < 4 && buf; k++) {
            uint32_t len = 0;
            if (read_chunk(buf, &len) != ESP_OK) {
                ok = false;
                break;
            }
            if (len) {
                feed(buf, len);
                got += len;
            }
            if (len < MAX_READ) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }

        (void)got;
        if (ok) {
            errors = 0;
            if (!g_gps.present) {
                ESP_LOGI(TAG, "GPS modul odgovara");
            }
            g_gps.present = true;      /* modul je tu; fix dolazi kad uhvati satelite */
        } else if (++errors >= 5) {
            /* modul ne odgovara: ne opterecuj sabirnicu, provjeri rijetko */
            if (g_gps.present) {
                ESP_LOGW(TAG, "GPS ne odgovara, provjera svakih 30 s");
            }
            g_gps.present = false;
            g_gps.fix = false;
            errors = 0;
            vTaskDelay(pdMS_TO_TICKS(30000));
            continue;
        }
        /* fix je star ako 5 s nema ispravne RMC recenice */
        if (g_gps.fix && (uint32_t)(esp_timer_get_time() / 1000) - g_gps.updated_ms > 5000) {
            g_gps.fix = false;
        }
        vTaskDelay(pdMS_TO_TICKS(PERIOD_MS));
    }
}

void gps_start(void)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus) {
        return;
    }
    /* LC76G ima reset na prosirivacu TCA9554 (P7, GPS_RST): pusti ga iz reseta */
    esp_io_expander_handle_t ex = bsp_io_expander_init();
    if (ex) {
        esp_io_expander_set_dir(ex, IO_EXPANDER_PIN_NUM_7, IO_EXPANDER_OUTPUT);
        esp_io_expander_set_level(ex, IO_EXPANDER_PIN_NUM_7, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_io_expander_set_level(ex, IO_EXPANDER_PIN_NUM_7, 1);
        ESP_LOGI(TAG, "GPS reset pusten (TCA9554 P7)");
    } else {
        ESP_LOGW(TAG, "Prosirivac TCA9554 nije dostupan");
    }
    const i2c_device_config_t cw = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_W, .scl_speed_hz = I2C_HZ};
    const i2c_device_config_t cr = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_R, .scl_speed_hz = I2C_HZ};
    if (i2c_master_bus_add_device(bus, &cw, &s_w) != ESP_OK || i2c_master_bus_add_device(bus, &cr, &s_r) != ESP_OK) {
        ESP_LOGW(TAG, "I2C uredaji nisu dodani");
        return;
    }
    /* stog u PSRAM-u: interna memorija ostaje za zaslon, Bluetooth i WiFi */
    xTaskCreateWithCaps(gps_task, "gps", 4096, NULL, 2, NULL, MALLOC_CAP_SPIRAM);
}
