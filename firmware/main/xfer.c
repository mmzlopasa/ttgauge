#include "xfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"

static const char *TAG = "xfer";

#define BOOT_TMP "/data/boot.tmp"
#define BOOT_PNG "/data/boot.png"

typedef enum { K_NONE, K_FW, K_BOOT } kind_t;
typedef enum { S_IDLE, S_RX, S_OK, S_ERR } state_t;

static kind_t s_kind;
static volatile state_t s_state;
static uint32_t s_size;
static volatile uint32_t s_off;      /* zapisano u flash / datoteku */
static volatile uint32_t s_rx;       /* primljeno preko Bluetootha */
static volatile bool s_end_req;

/* Bluetooth samo sprema u prsten (PSRAM), zasebna nit pise u flash:
 * brisanje sektora tako nikad ne koci Bluetooth vezu. */
#define RING_SZ (96 * 1024)
#define CHUNK   4096
static uint8_t *s_ring;
static volatile uint32_t s_head, s_tail;   /* head = upis (BT), tail = citanje (pisac) */
static TaskHandle_t s_writer;
static SemaphoreHandle_t s_mtx;   /* Bluetooth i pisac ne diraju OTA istovremeno */
#define LOCK()   xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGiveRecursive(s_mtx)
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

/* Greska u Bluetooth niti: samo se zabiljezi, OTA zatvara pisac (pod kljucem) */
static volatile bool s_fail_req;
static void fail_req(const char *why)
{
    snprintf(s_err, sizeof(s_err), "%s", why);
    s_fail_req = true;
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

static void writer_task(void *arg);

static void begin(kind_t k, uint32_t size)
{
    if (s_state == S_RX) {
        fail("previous transfer aborted");
    }
    s_err[0] = 0;
    s_off = 0;
    s_rx = 0;
    s_head = s_tail = 0;
    s_end_req = false;
    s_fail_req = false;
    s_size = size;
    s_kind = k;
    if (k == K_FW) {
        s_part = esp_ota_get_next_update_partition(NULL);
        if (!s_part) {
            fail("no OTA partition");
            return;
        }
        if (size == 0 || size > s_part->size) {
            fail("firmware too large");
            return;
        }
        /* brise se usput, sektor po sektor (bez dugog cekanja na pocetku) */
        if (esp_ota_begin(s_part, OTA_WITH_SEQUENTIAL_WRITES, &s_ota) != ESP_OK) {
            fail("OTA cannot start");
            return;
        }
    } else {
        if (size == 0 || size > 1024 * 1024) {
            fail("image too large");
            return;
        }
        s_f = fopen(BOOT_TMP, "wb");
        if (!s_f) {
            fail("internal storage not ready");
            return;
        }
    }
    if (!s_ring) {
        s_ring = heap_caps_malloc(RING_SZ, MALLOC_CAP_SPIRAM);
    }
    if (!s_ring) {
        fail("no memory for buffer");
        return;
    }
    s_state = S_RX;
    /* stog mora biti interni (nit pise u flash); postoji samo tijekom prijenosa */
    if (!s_writer && xTaskCreate(writer_task, "xfer_wr", 3072, NULL, 2, &s_writer) != pdPASS) {
        s_writer = NULL;
        fail("not enough memory on the gauge");
        return;
    }
    ESP_LOGI(TAG, "Prijenos %s, %lu B", k == K_FW ? "firmwarea" : "boot slike", (unsigned long)size);
}

static void do_end(void)
{
    if (s_state != S_RX) {
        return;
    }
    if (s_off != s_size) {
        fail("incomplete transfer");
        return;
    }
    if (s_kind == K_FW) {
        esp_err_t e = esp_ota_end(s_ota);
        s_ota = 0;
        if (e != ESP_OK) {
            s_kind = K_NONE;
            fail(e == ESP_ERR_OTA_VALIDATE_FAILED ? "invalid firmware" : "OTA finish failed");
            return;
        }
        if (esp_ota_set_boot_partition(s_part) != ESP_OK) {
            s_kind = K_NONE;
            fail("cannot set new firmware");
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
            fail("saving image failed");
            return;
        }
        s_state = S_OK;
        s_kind = K_NONE;
        ESP_LOGI(TAG, "Boot slika spremljena");
    }
}

bool xfer_cmd(const char *s)
{
    if (!s_mtx) {
        return false;
    }
    LOCK();
    bool r = true;
    if (strncmp(s, "xfer:fw:", 8) == 0) {
        begin(K_FW, (uint32_t)strtoul(s + 8, NULL, 10));
    } else if (strncmp(s, "xfer:boot:", 10) == 0) {
        begin(K_BOOT, (uint32_t)strtoul(s + 10, NULL, 10));
    } else if (strcmp(s, "xfer:end") == 0) {
        s_end_req = true;   /* pisac zavrsi kad isprazni prsten */
    } else if (strcmp(s, "xfer:abort") == 0) {
        if (s_state == S_RX) {
            fail("aborted");
        }
        s_state = S_IDLE;
    } else if (strcmp(s, "boot:del") == 0) {
        unlink(BOOT_PNG);
        ESP_LOGI(TAG, "Boot slika obrisana");
    } else {
        r = false;
    }
    UNLOCK();
    return r;
}

void xfer_data(const uint8_t *d, size_t n)
{
    if (s_state != S_RX || n < 4 || !s_ring) {
        return;
    }
    if (s_fail_req) {
        return;
    }
    const uint32_t off = d[0] | (d[1] << 8) | (d[2] << 16) | ((uint32_t)d[3] << 24);
    d += 4;
    n -= 4;
    if (off != s_rx) {
        fail_req("packet lost");
        return;
    }
    if (s_rx + n > s_size) {
        fail_req("too much data");
        return;
    }
    const uint32_t used = s_head - s_tail;
    if (used + n > RING_SZ) {
        fail_req("gauge buffer overflow");
        return;
    }
    for (size_t i = 0; i < n; i++) {
        s_ring[(s_head + i) % RING_SZ] = d[i];
    }
    s_head += n;
    s_rx += n;
}

static void writer_task(void *arg)
{
    (void)arg;
    /* blok u PSRAM-u (flash driver ga sam prebacuje); stog je interni ali nit postoji samo tijekom prijenosa */
    uint8_t *chunk = heap_caps_malloc(CHUNK, MALLOC_CAP_SPIRAM);
    if (!chunk) {
        fail_req("no memory");
    }
    for (;;) {
        LOCK();
        if (s_state != S_RX) {
            /* prijenos gotov ili prekinut: nit nestaje i vraca memoriju */
            s_writer = NULL;
            UNLOCK();
            break;
        }
        if (s_fail_req || !chunk) {
            char why[48];
            snprintf(why, sizeof(why), "%s", s_err);
            fail(why);
            s_fail_req = false;
            UNLOCK();
            continue;
        }
        const uint32_t avail = s_head - s_tail;
        if (avail == 0) {
            if (s_end_req) {
                s_end_req = false;
                do_end();
            }
            UNLOCK();
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        const uint32_t n = avail > CHUNK ? CHUNK : avail;
        for (uint32_t i = 0; i < n; i++) {
            chunk[i] = s_ring[(s_tail + i) % RING_SZ];
        }
        bool ok;
        if (s_kind == K_FW) {
            ok = esp_ota_write(s_ota, chunk, n) == ESP_OK;
        } else {
            ok = s_f && fwrite(chunk, 1, n, s_f) == n;
        }
        if (!ok) {
            fail(s_kind == K_FW ? "flash write failed" : "image write failed");
        } else {
            s_tail += n;
            s_off += n;
        }
        UNLOCK();
        taskYIELD();
    }
    free(chunk);
    vTaskDelete(NULL);
}

void xfer_init(void)
{
    /* samo mutex; prsten i nit nastaju tek kad prijenos krene (interna RAM treba zaslonu) */
    s_mtx = xSemaphoreCreateRecursiveMutex();
}

char *xfer_status_json(void)
{
    static const char *const ST[] = { "idle", "rx", "ok", "err" };
    char *b = malloc(160);
    if (b) {
        snprintf(b, 160, "{\"st\":\"%s\",\"off\":%lu,\"rx\":%lu,\"size\":%lu,\"end\":%d,\"err\":\"%s\"}",
                 ST[s_fail_req ? S_ERR : s_state], (unsigned long)s_off, (unsigned long)s_rx, (unsigned long)s_size, s_end_req ? 1 : 0, s_err);
    }
    return b;
}

bool xfer_active(void)
{
    return s_state == S_RX;
}
