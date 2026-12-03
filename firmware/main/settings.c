#include "settings.h"

#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "settings";

#define NVS_NS "ui"

settings_t g_settings;

const char *const g_page_names[UI_PAGE_COUNT] = {
    "Clock", "Engine", "Temps", "Intake", "Live data", "Fuel", "Knock", "0-100", "G-force",
};

static void defaults(void)
{
    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        g_settings.order[i] = (uint8_t)i;
    }
    g_settings.order_n = UI_PAGE_COUNT;
    g_settings.demo = true;
}

void settings_load(void)
{
    defaults();
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    uint8_t buf[UI_PAGE_COUNT];
    size_t len = sizeof(buf);
    if (nvs_get_blob(h, "order", buf, &len) == ESP_OK && len >= 1 && len <= UI_PAGE_COUNT) {
        bool ok = true;
        for (size_t i = 0; i < len; i++) {
            if (buf[i] >= UI_PAGE_COUNT) {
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
    uint8_t v;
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
    nvs_commit(h);
    nvs_close(h);
}
