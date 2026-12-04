#include "ui_theme.h"

#include <string.h>
#include "nvs.h"

ui_theme_t g_theme;

void theme_defaults(ui_theme_t *t)
{
    t->accent = 0x2E7BFF;
    t->light = 0x7FB2FF;
    t->ice = 0xA9D6FF;
    t->deep = 0x123C9C;
    t->warn = 0xFF2D2D;
    t->text = 0xF4F6FA;
    t->ring_style = 0;
    t->seg_n = 60;
    t->seg_w = 10;
    t->glow = 70;
}

uint32_t theme_dim(uint32_t c, uint8_t keep)
{
    const uint32_t r = ((c >> 16) & 0xFF) * keep / 255;
    const uint32_t g = ((c >> 8) & 0xFF) * keep / 255;
    const uint32_t b = (c & 0xFF) * keep / 255;
    return (r << 16) | (g << 8) | b;
}

void theme_load(void)
{
    theme_defaults(&g_theme);
    nvs_handle_t h;
    if (nvs_open("theme", NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    ui_theme_t t;
    size_t n = sizeof(t);
    if (nvs_get_blob(h, "t", &t, &n) == ESP_OK && n == sizeof(t)) {
        if (t.seg_n < 24 || t.seg_n > 72) {
            t.seg_n = 60;
        }
        if (t.seg_w < 3 || t.seg_w > 16) {
            t.seg_w = 10;
        }
        if (t.ring_style > 1) {
            t.ring_style = 0;
        }
        g_theme = t;
    }
    nvs_close(h);
}

void theme_save(void)
{
    nvs_handle_t h;
    if (nvs_open("theme", NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_blob(h, "t", &g_theme, sizeof(g_theme));
    nvs_commit(h);
    nvs_close(h);
}
