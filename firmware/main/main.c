#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"
#include "lvgl.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"

#include "rtc_pcf85063.h"
#include "ui.h"
#include "disp.h"
#include "settings.h"
#include "vdata.h"
#include "ble.h"
#include "gps.h"
#include "obd.h"
#include "power.h"
#include "ui_theme.h"
#include "esp_spiffs.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

#define SD_MOUNT_POINT "/sdcard"

/* SD kartica (1-bit SDMMC: CMD=GPIO1, CLK=GPIO2, D0=GPIO3).
 * Montiramo je sami da program ne stane ako kartica nije umetnuta. */
static esp_err_t sdcard_mount(void)
{
    const esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = GPIO_NUM_2;
    slot.cmd = GPIO_NUM_1;
    slot.d0 = GPIO_NUM_3;
    slot.d1 = GPIO_NUM_NC;
    slot.d2 = GPIO_NUM_NC;
    slot.d3 = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    sdmmc_card_t *card = NULL;
    return esp_vfs_fat_sdmmc_mount(SD_MOUNT_POINT, &host, &slot, &mount_cfg, &card);
}

/* Zagreb: CET zimi, CEST ljeti */
#define TZ_LOCAL "CET-1CEST,M3.5.0,M10.5.0/3"

/* Vrijeme kad je firmware kompajliran (lokalno vrijeme racunala), kao rezervni izvor. */
static time_t build_time_utc(void)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mon[4] = {0};
    struct tm t = {0};
    sscanf(__DATE__, "%3s %d %d", mon, &t.tm_mday, &t.tm_year);
    sscanf(__TIME__, "%d:%d:%d", &t.tm_hour, &t.tm_min, &t.tm_sec);
    const char *p = strstr(months, mon);
    t.tm_mon = p ? (int)((p - months) / 3) : 0;
    t.tm_year -= 1900;
    t.tm_isdst = -1;
    return mktime(&t); /* TZ je vec postavljen, pa mktime vraca UTC */
}

static void time_init(void)
{
    setenv("TZ", TZ_LOCAL, 1);
    tzset();

    time_t now = 0;
    esp_err_t err = pcf_rtc_init(bsp_i2c_get_handle());
    if (err == ESP_OK) {
        err = pcf_rtc_read(&now);
    }

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Vrijeme iz RTC-a");
    } else {
        now = build_time_utc();
        ESP_LOGW(TAG, "RTC nije postavljen (%s), koristim vrijeme kompajliranja",
                 esp_err_to_name(err));
        if (pcf_rtc_write(now) != ESP_OK) {
            ESP_LOGW(TAG, "Upis u RTC nije uspio");
        }
    }

    struct timeval tv = { .tv_sec = now, .tv_usec = 0 };
    settimeofday(&tv, NULL);

    struct tm lt;
    localtime_r(&now, &lt);
    ESP_LOGI(TAG, "Lokalno vrijeme: %02d.%02d.%04d %02d:%02d:%02d",
             lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
}

/* Interna memorija za slike s mobitela (particija "storage", /data).
 * Prvo brzo montiranje; ako jos nije formatirana, formatira se u pozadini
 * (prvi put traje nekoliko sekundi) da ne usporava paljenje. */
static esp_err_t data_mount(bool format)
{
    const esp_vfs_spiffs_conf_t conf = {
        .base_path = "/data",
        .partition_label = "storage",
        .max_files = 4,
        .format_if_mount_failed = format,
    };
    return esp_vfs_spiffs_register(&conf);
}

static void data_format_task(void *arg)
{
    (void)arg;
    /* tek nakon animacije paljenja: brisanje flasha nakratko koci procesor */
    vTaskDelay(pdMS_TO_TICKS(8000));
    ESP_LOGI(TAG, "Pripremam internu memoriju za slike...");
    esp_err_t err = data_mount(true);
    ESP_LOGI(TAG, "Interna memorija: %s", esp_err_to_name(err));
    vTaskDelete(NULL);
}

static void ram_log(const char *where)
{
    ESP_LOGI(TAG, "RAM %s: interna slobodno %u B (najveci blok %u B), PSRAM %u KB", where,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}

/* Blok za stog LVGL niti zauzet na samom pocetku: kasnije ga interna RAM
 * (nakon Bluetootha i zaslona) vise ne bi mogla dati u komadu. Oslobada se
 * neposredno prije pokretanja LVGL niti (disp.c). */
void *g_lvgl_reserve;

void app_main(void)
{
    g_lvgl_reserve = heap_caps_malloc(9 * 1024, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    settings_load();
    /* probudjen pokretom u parkiranom autu? ako kontakt nije upaljen, odmah natrag na spavanje */
    power_boot_check();
    theme_load();
    g_vdata.demo = g_settings.demo;

    const bool data_ok = data_mount(false) == ESP_OK;

    /* Bluetooth prvi: njegov kontroler treba blok interne RAM koji kasnije ne bi nasao */
    ram_log("prije Bluetootha");
    ble_start();
    ram_log("nakon Bluetootha");

    if (sdcard_mount() == ESP_OK) {
        ESP_LOGI(TAG, "SD kartica montirana na /sdcard");
    } else {
        ESP_LOGW(TAG, "SD kartica nije dostupna");
    }

    /* Ekran se pali crn i sa svjetlinom 0 (bez bijelog bljeska) */
    ram_log("prije zaslona");
    if (!disp_start()) {
        ESP_LOGE(TAG, "Ekran se nije pokrenuo");
        return;
    }

    time_init();
    gps_start();
    obd_start();  /* CAN preko OBD-a: kad auto odgovori, pravi podaci zamijene demo */  /* I2C je spreman; GPS ujedno ispravlja sat */
    ui_start();   /* sam zakljucava LVGL */
    bsp_display_lock(-1);
    power_start();   /* auto ugasen -> odjava -> san */
    bsp_display_unlock();

    if (!data_ok) {
        xTaskCreate(data_format_task, "data_fmt", 4096, NULL, 1, NULL);
    }
    ram_log("nakon zaslona");
}
