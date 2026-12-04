#include "xfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bsp/esp-bsp.h"
#include "lvgl.h"

static const char *TAG = "xfer";

#define BOOT_TMP "/data/boot.tmp"
#define BOOT_PNG "/data/boot.png"

typedef enum { K_NONE, K_FW, K_BOOT } kind_t;
typedef enum { S_IDLE, S_RX, S_OK, S_ERR } state_t;

static kind_t s_kind;
static state_t s_state;
static uint32_t s_size, s_off;
static char s_err[48];
static esp_ota_handle_t s_ota;
static const esp_partition_t *s_part;
static FILE *s_f;

static void fail(const char *why)
{
    ESP_LOGE(TAG, "%s (na %lu / %lu)", why, (unsigned long)s_off, (unsigned long)s_size);
    snprintf(s_err, sizeof(s_err), "%s", why);
    if (s_kind == K_FW && s_ota) {
        esp_ota_abort(s_ota);
    }
    if (s_f) {
        fclose(s_f);
        s_f = NULL;
        unlink(BOOT_TMP);
    }
    s_ota = 0;
    s_kind = K_NONE;
    s_state = S_ERR;
}

static void restart_cb(void *arg)
{
    (void)arg;
    esp_restart();
}

static void restart_later(uint32_t ms)
{
    const esp_timer_create_args_t a = { .callback = restart_cb, .name = "xfer_rst" };
    esp_timer_handle_t t;
    if (esp_timer_create(&a, &t) == ESP_OK) {
        esp_timer_start_once(t, (uint64_t)ms * 1000);
    } else {
        esp_restart();
    }
}

static void begin(kind_t k, uint32_t size)
{
    if (s_state == S_RX) {
        fail("prekinut prethodni prijenos");
    }
    s_err[0] = 0;
    s_off = 0;
    s_size = size;
    s_kind = k;
    if (k == K_FW) {
        s_part = esp_ota_get_next_update_partition(NULL);
        if (!s_part) {
            fail("nema OTA particije");
            return;
        }
        if (size == 0 || size > s_part->size) {
            fail("firmware je prevelik");
            return;
        }
        /* brise se usput, sektor po sektor (bez dugog cekanja na pocetku) */
        if (esp_ota_begin(s_part, OTA_WITH_SEQUENTIAL_WRITES, &s_ota) != ESP_OK) {
            fail("OTA se ne moze pokrenuti");
            return;
        }
    } else {
        if (size == 0 || size > 1024 * 1024) {
            fail("slika je prevelika");
            return;
        }
        s_f = fopen(BOOT_TMP, "wb");
        if (!s_f) {
            fail("interna memorija nije spremna");
            return;
        }
    }
    s_state = S_RX;
    ESP_LOGI(TAG, "Prijenos %s, %lu B", k == K_FW ? "firmwarea" : "boot slike", (unsigned long)size);
}

static void end(void)
{
    if (s_state != S_RX) {
        return;
    }
    if (s_off != s_size) {
        fail("nepotpun prijenos");
        return;
    }
    if (s_kind == K_FW) {
        esp_err_t e = esp_ota_end(s_ota);
        s_ota = 0;
        if (e != ESP_OK) {
            s_kind = K_NONE;
            fail(e == ESP_ERR_OTA_VALIDATE_FAILED ? "firmware nije ispravan" : "zavrsetak OTA nije uspio");
            return;
        }
        if (esp_ota_set_boot_partition(s_part) != ESP_OK) {
            s_kind = K_NONE;
            fail("ne mogu postaviti novi firmware");
            return;
        }
        s_state = S_OK;
        s_kind = K_NONE;
        ESP_LOGI(TAG, "Firmware primljen, ponovno pokretanje");
        restart_later(1500);
    } else {
        fclose(s_f);
        s_f = NULL;
        unlink(BOOT_PNG);
        if (rename(BOOT_TMP, BOOT_PNG) != 0) {
            fail("spremanje slike nije uspjelo");
            return;
        }
        s_state = S_OK;
        s_kind = K_NONE;
        ESP_LOGI(TAG, "Boot slika spremljena");
    }
}

bool xfer_cmd(const char *s)
{
    if (strncmp(s, "xfer:fw:", 8) == 0) {
        begin(K_FW, (uint32_t)strtoul(s + 8, NULL, 10));
    } else if (strncmp(s, "xfer:boot:", 10) == 0) {
        begin(K_BOOT, (uint32_t)strtoul(s + 10, NULL, 10));
    } else if (strcmp(s, "xfer:end") == 0) {
        end();
    } else if (strcmp(s, "xfer:abort") == 0) {
        if (s_state == S_RX) {
            fail("prekinuto");
        }
        s_state = S_IDLE;
    } else if (strcmp(s, "boot:del") == 0) {
        unlink(BOOT_PNG);
        ESP_LOGI(TAG, "Boot slika obrisana");
    } else {
        return false;
    }
    return true;
}

void xfer_data(const uint8_t *d, size_t n)
{
    if (s_state != S_RX || n < 4) {
        return;
    }
    const uint32_t off = d[0] | (d[1] << 8) | (d[2] << 16) | ((uint32_t)d[3] << 24);
    d += 4;
    n -= 4;
    if (off != s_off) {
        fail("izgubljen paket");
        return;
    }
    if (s_off + n > s_size) {
        fail("previse podataka");
        return;
    }
    if (s_kind == K_FW) {
        if (esp_ota_write(s_ota, d, n) != ESP_OK) {
            fail("upis u flash nije uspio");
            return;
        }
    } else if (fwrite(d, 1, n, s_f) != n) {
        fail("upis slike nije uspio");
        return;
    }
    s_off += n;
}

char *xfer_status_json(void)
{
    static const char *const ST[] = { "idle", "rx", "ok", "err" };
    char *b = malloc(128);
    if (b) {
        snprintf(b, 128, "{\"st\":\"%s\",\"off\":%lu,\"size\":%lu,\"err\":\"%s\"}", ST[s_state],
                 (unsigned long)s_off, (unsigned long)s_size, s_err);
    }
    return b;
}

bool xfer_active(void)
{
    return s_state == S_RX;
}

/* ---------- nadogradnja sa SD kartice ---------- */

static lv_obj_t *s_lbl;

static void sd_msg(const char *t)
{
    bsp_display_lock(-1);
    if (!s_lbl) {
        lv_obj_t *scr = lv_obj_create(NULL);
        lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
        s_lbl = lv_label_create(scr);
        lv_obj_set_style_text_color(s_lbl, lv_color_hex(0xF4F6FA), 0);
        lv_obj_set_style_text_align(s_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(s_lbl);
        lv_screen_load(scr);
    }
    lv_label_set_text(s_lbl, t);
    bsp_display_unlock();
}

void xfer_sd_update(void)
{
    static const char *const NAMES[] = { "/sdcard/update.bin", "/sdcard/ttgauge-firmware.bin" };
    const char *path = NULL;
    struct stat st;
    for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
        if (stat(NAMES[i], &st) == 0 && st.st_size > 0) {
            path = NAMES[i];
            break;
        }
    }
    if (!path) {
        return;
    }
    ESP_LOGI(TAG, "Nadogradnja sa SD kartice: %s (%ld B)", path, (long)st.st_size);
    FILE *f = fopen(path, "rb");
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    uint8_t *buf = malloc(4096);
    esp_ota_handle_t h = 0;
    bool ok = f && part && buf && (uint32_t)st.st_size <= part->size &&
              esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h) == ESP_OK;
    long done = 0;
    int last_pct = -1;
    while (ok) {
        const size_t n = fread(buf, 1, 4096, f);
        if (n == 0) {
            break;
        }
        if (esp_ota_write(h, buf, n) != ESP_OK) {
            ok = false;
            break;
        }
        done += (long)n;
        const int pct = (int)(done * 100 / st.st_size);
        if (pct != last_pct) {
            last_pct = pct;
            char m[48];
            snprintf(m, sizeof(m), "NADOGRADNJA SA SD\n%d %%", pct);
            sd_msg(m);
        }
    }
    if (f) {
        fclose(f);
    }
    free(buf);
    if (ok && done == st.st_size && esp_ota_end(h) == ESP_OK && esp_ota_set_boot_partition(part) == ESP_OK) {
        char done_path[64];
        snprintf(done_path, sizeof(done_path), "%s.done", path);
        unlink(done_path);
        rename(path, done_path);   /* da se ne flasha opet */
        sd_msg("NADOGRADNJA GOTOVA\nPONOVNO POKRETANJE");
        vTaskDelay(pdMS_TO_TICKS(1200));
        esp_restart();
    }
    if (h) {
        esp_ota_abort(h);
    }
    ESP_LOGE(TAG, "Nadogradnja sa SD kartice nije uspjela");
    sd_msg("NADOGRADNJA SA SD\nNIJE USPJELA");
    vTaskDelay(pdMS_TO_TICKS(2500));
    char bad[64];
    snprintf(bad, sizeof(bad), "%s.bad", path);
    unlink(bad);
    rename(path, bad);
}
