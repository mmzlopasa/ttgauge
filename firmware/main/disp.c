#include <stdlib.h>
#include "disp.h"

#include <string.h>

#include "esp_log.h"
#include "esp_check.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_touch.h"
#include "esp_lv_adapter.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"

static const char *TAG = "disp";

/* Iz BSP-a (nije u javnom zaglavlju, ali funkcija je javna). */
esp_err_t bsp_touch_new(const bsp_display_cfg_t *cfg, esp_lcd_touch_handle_t *ret_touch);

#define BUF_LINES   16          /* 2 x 466 x 16 x 2 B = ~30 KB interne memorije */
#define CLEAR_LINES 16

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_panel_handle_t s_panel;

/* Ista inicijalizacija kao u BSP-u, ali svjetlina 0 i bez "display on" (0x29). */
static const co5300_lcd_init_cmd_t s_init_cmds[] = {
    {0xFE, (uint8_t[]){0x20}, 1, 0},
    {0x19, (uint8_t[]){0x10}, 1, 0},
    {0x1C, (uint8_t[]){0xA0}, 1, 0},

    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 0},
    {0x51, (uint8_t[]){0x00}, 1, 0},
    {0x63, (uint8_t[]){0xFF}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 600},
    {0x11, NULL, 0, 600},
};

/* Crna traka za brisanje memorije ekrana (staticno = interna RAM, DMA). */
static uint16_t s_black[BSP_LCD_H_RES * CLEAR_LINES];

static void rounder_cb(lv_event_t *e)
{
    /* CO5300 trazi parne pocetne i neparne krajnje koordinate */
    lv_area_t *a = (lv_area_t *)lv_event_get_param(e);
    a->x1 = (a->x1 >> 1) << 1;
    a->y1 = (a->y1 >> 1) << 1;
    a->x2 = ((a->x2 >> 1) << 1) + 1;
    a->y2 = ((a->y2 >> 1) << 1) + 1;
}

esp_err_t disp_brightness_set(int percent)
{
    if (!s_io) {
        return ESP_ERR_INVALID_STATE;
    }
    if (percent < 0) {
        percent = 0;
    } else if (percent > 100) {
        percent = 100;
    }
    const uint8_t v = (uint8_t)(percent * 255 / 100);
    const int cmd = (0x02 << 24) | (0x51 << 8);
    return esp_lcd_panel_io_tx_param(s_io, cmd, &v, 1);
}

static esp_err_t panel_create(void)
{
    const spi_bus_config_t buscfg = CO5300_PANEL_BUS_QSPI_CONFIG(
        BSP_LCD_PCLK, BSP_LCD_DATA0, BSP_LCD_DATA1, BSP_LCD_DATA2, BSP_LCD_DATA3,
        BSP_LCD_H_RES * (BUF_LINES + 2) * BSP_LCD_BITS_PER_PIXEL / 8);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(BSP_LCD_SPI_NUM, &buscfg, SPI_DMA_CH_AUTO), TAG, "spi bus");

    esp_lcd_panel_io_spi_config_t io_config = CO5300_PANEL_IO_QSPI_CONFIG(BSP_LCD_CS, NULL, NULL);
    io_config.trans_queue_depth = 10;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_NUM, &io_config, &s_io),
                        TAG, "panel io");

    co5300_vendor_config_t vendor_config = {
        .init_cmds = s_init_cmds,
        .init_cmds_size = sizeof(s_init_cmds) / sizeof(s_init_cmds[0]),
        .flags = {
            .use_qspi_interface = 1,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = BSP_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = BSP_LCD_BITS_PER_PIXEL,
        .vendor_config = &vendor_config,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_co5300(s_io, &panel_config, &s_panel), TAG, "panel");
    esp_lcd_panel_set_gap(s_panel, 0x06, 0);
    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);

    /* Memorija ekrana u crno, tek onda ukljuci prikaz (svjetlina je i dalje 0) */
    memset(s_black, 0, sizeof(s_black));
    for (int y = 0; y < BSP_LCD_V_RES; y += CLEAR_LINES) {
        int y_end = y + CLEAR_LINES;
        if (y_end > BSP_LCD_V_RES) {
            y_end = BSP_LCD_V_RES;
        }
        esp_lcd_panel_draw_bitmap(s_panel, 0, y, BSP_LCD_H_RES, y_end, s_black);
    }
    esp_lcd_panel_disp_on_off(s_panel, true);
    return ESP_OK;
}

lv_display_t *disp_start(void)
{
    bsp_display_cfg_t cfg = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_0,
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
        .touch_flags = {
            .swap_xy = 0,
            .mirror_x = 1,
            .mirror_y = 1,
        },
    };

    if (esp_lv_adapter_init(&cfg.lv_adapter_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "adapter init");
        return NULL;
    }
    if (panel_create() != ESP_OK) {
        return NULL;
    }

    esp_lv_adapter_display_config_t disp_cfg = {
        .panel = s_panel,
        .panel_io = s_io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = cfg.rotation,
            .hor_res = BSP_LCD_H_RES,
            .ver_res = BSP_LCD_V_RES,
            .buffer_height = BUF_LINES,
            .use_psram = false,
            .enable_ppa_accel = false,
            .require_double_buffer = true,
        },
        .tear_avoid_mode = cfg.tear_avoid_mode,
        .te_sync = {
            .gpio_num = -1,     /* TE linija nije spojena */
        },
    };
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_cfg);
    /* Ako interne memorije ponestane, zaslon se ipak pali s manjim medjuspremnikom (malo sporije) */
    static const int fallback[] = { 12, 8, 6 };
    for (int i = 0; !disp && i < 3; i++) {
        ESP_LOGW(TAG, "malo interne RAM, medjuspremnik %d linija", fallback[i]);
        disp_cfg.profile.buffer_height = fallback[i];
        disp = esp_lv_adapter_register_display(&disp_cfg);
    }
    if (!disp) {
        ESP_LOGE(TAG, "register display");
        return NULL;
    }
    lv_display_add_event_cb(disp, rounder_cb, LV_EVENT_INVALIDATE_AREA, NULL);

    esp_lcd_touch_handle_t tp = NULL;
    if (bsp_touch_new(&cfg, &tp) == ESP_OK && tp) {
        const esp_lv_adapter_touch_config_t touch_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, tp);
        if (!esp_lv_adapter_register_touch(&touch_cfg)) {
            ESP_LOGW(TAG, "touch register");
        }
    } else {
        ESP_LOGW(TAG, "touch init");
    }

    /* Prvi ekran crn (zadana tema bi bila bijela) */
    lv_obj_t *scr = lv_display_get_screen_active(disp);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    extern void *g_lvgl_reserve;
    free(g_lvgl_reserve);          /* rezervirani blok sad dobiva LVGL nit */
    g_lvgl_reserve = NULL;
    if (esp_lv_adapter_start() != ESP_OK) {
        ESP_LOGE(TAG, "adapter start");
        return NULL;
    }
    ESP_LOGI(TAG, "Ekran pokrenut (interni medjuspremnik %d linija)", BUF_LINES);
    return disp;
}
