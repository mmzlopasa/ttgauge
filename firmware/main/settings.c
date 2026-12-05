#include "settings.h"

#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "settings";

#define NVS_NS "ui"

settings_t g_settings;

const char *const g_page_names[UI_PAGE_COUNT] = {
    "Clock", "Engine", "Temps", "Intake", "Live data", "Fuel", "Knock", "0-100", "G-force", "Ghost", "GPS", "Map", "Dyno", "Top pulls", "Exhaust",
};

static void defaults(void)
{
    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        g_settings.order[i] = (uint8_t)i;
    }
    g_settings.order_n = UI_PAGE_COUNT;
    g_settings.demo = true;
    g_settings.auto_off = true;
    g_settings.off_delay_s = 30;
    g_settings.shift_rpm = 6200;
    g_settings.shift_cold = 4500;
    g_settings.cold_oil = 70;
}

void settings_load(void)
{
    defaults();
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    uint8_t buf[UI_ID_MAX];
    size_t len = sizeof(buf);
    if (nvs_get_blob(h, "order", buf, &len) == ESP_OK && len >= 1 && len <= UI_ID_MAX) {
        bool ok = true;
        for (size_t i = 0; i < len; i++) {
            if (buf[i] >= UI_ID_MAX) {
                ok = false;
            }
        }
        if (ok) {
            for (size_t i = 0; i < len; i++) {
                g_settings.order[i] = buf[i];
            }
            g_settings.order_n = (uint8_t)len;
        }
    }
    /* Novi ugradeni ekrani (npr. Ghost) dodaju se u spremljeni redoslijed,
     * odmah iza prvog ekrana, da se vide bez diranja postavki. */
    uint8_t known = 9;   /* prije oznake "pages" firmware je imao 9 ugradenih ekrana */
    nvs_get_u8(h, "pages", &known);
    for (int id = known; id < UI_PAGE_COUNT; id++) {
        bool have = false;
        for (int i = 0; i < g_settings.order_n; i++) {
            if (g_settings.order[i] == id) {
                have = true;
            }
        }
        if (!have && g_settings.order_n < UI_ID_MAX) {
            const int at = g_settings.order_n > 0 ? 1 : 0;
            for (int i = g_settings.order_n; i > at; i--) {
                g_settings.order[i] = g_settings.order[i - 1];
            }
            g_settings.order[at] = (uint8_t)id;
            g_settings.order_n++;
        }
    }
    uint16_t u16;
    if (nvs_get_u16(h, "sh", &u16) == ESP_OK && u16 >= 2000 && u16 <= 9000) {
        g_settings.shift_rpm = u16;
    }
    if (nvs_get_u16(h, "shc", &u16) == ESP_OK && u16 >= 2000 && u16 <= 9000) {
        g_settings.shift_cold = u16;
    }
    uint8_t co;
    if (nvs_get_u8(h, "co", &co) == ESP_OK && co >= 20 && co <= 120) {
        g_settings.cold_oil = co;
    }
    uint8_t v;
    int16_t i16;
    if (nvs_get_i16(h, "rot2", &i16) == ESP_OK && i16 >= -300 && i16 <= 300) {
        g_settings.rot_x10 = i16;
    }
    uint8_t ao;
    if (nvs_get_u8(h, "ao", &ao) == ESP_OK) {
        g_settings.auto_off = ao != 0;
    }
    if (nvs_get_u8(h, "aod", &ao) == ESP_OK && ao >= 10 && ao <= 250) {
        g_settings.off_delay_s = ao;
    }
    if (nvs_get_u8(h, "demo", &v) == ESP_OK) {
        g_settings.demo = v != 0;
    }
    nvs_close(h);
    ESP_LOGI(TAG, "Ucitano: %u ekrana, demo %d", g_settings.order_n, g_settings.demo);
}

void settings_save(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_blob(h, "order", g_settings.order, g_settings.order_n);
    nvs_set_u8(h, "demo", g_settings.demo ? 1 : 0);
    nvs_set_u8(h, "pages", UI_PAGE_COUNT);
    nvs_set_u16(h, "sh", g_settings.shift_rpm);
    nvs_set_u16(h, "shc", g_settings.shift_cold);
    nvs_set_u8(h, "co", g_settings.cold_oil);
    nvs_set_i16(h, "rot2", g_settings.rot_x10);
    nvs_set_u8(h, "ao", g_settings.auto_off ? 1 : 0);
    nvs_set_u8(h, "aod", g_settings.off_delay_s);
    nvs_commit(h);
    nvs_close(h);
}
