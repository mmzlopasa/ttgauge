#include <stdlib.h>
#include "disp.h"
#include "settings.h"
#include "esp_heap_caps.h"
#include <string.h>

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

/* ---------- softverska rotacija slike (za ugradnju koja nije ravna) ----------
 * LVGL crta normalno; kod slanja na zaslon slika se zakrene za proizvoljan kut.
 * Svaki nacrtani dio se prvo upise u sjenu cijelog zaslona (PSRAM), a na kraju
 * slike se salje samo zakrenuti okvir promijenjenog dijela. Kod kuta 0 nema troska. */
#include "lvgl_private.h"
#include "esp_lv_adapter_display.h"
#include <math.h>

#define RW BSP_LCD_H_RES
static uint16_t *s_shadow;              /* nezakrenuta slika cijelog zaslona */
static volatile int32_t s_cos16 = 65536, s_sin16;   /* 16.16 */
static volatile bool s_rot_on;
static lv_area_t s_dirty;
static bool s_dirty_any;
static lv_display_t *s_disp;
static lv_indev_read_cb_t s_touch_orig;
/* dijagnostika za aplikaciju */
volatile uint32_t g_rot_calls, g_rot_frames;
volatile int g_rot_state;   /* 0 iskljuceno, 1 radi, -1 nema memorije, -2 hook nije prijavljen */

static inline void wait_tx_done(void)
{
    /* naredbeni paket ceka da se zavrse svi poslani blokovi slike (NOP) */
    esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | (0x00 << 8), NULL, 0);
}

/* Zakrenuti red: za izlazne piksele x0..x1 u redu y uzorak iz sjene (najblizi). */
static void IRAM_ATTR rot_row(uint16_t *out, int x0, int x1, int y)
{
    const int32_t c = s_cos16, sn = s_sin16;
    /* sredina zaslona 232.5 -> radimo u pola piksela */
    const int32_t dx = (2 * x0 + 1 - RW), dy = (2 * y + 1 - RW);
    int32_t sx = (RW << 15) + (dx * c + dy * sn) / 2 - 32768;
    int32_t sy = (RW << 15) + (dy * c - dx * sn) / 2 - 32768;
    sx += 32768;
    sy += 32768;
    for (int x = x0; x <= x1; x++) {
        const uint32_t px = (uint32_t)(sx >> 16), py = (uint32_t)(sy >> 16);
        *out++ = (px < RW && py < RW) ? s_shadow[py * RW + px] : 0;
        sx += c;
        sy -= sn;
    }
}

static esp_err_t rot_draw(lv_display_t *disp, esp_lcd_panel_handle_t panel, int x_start, int y_start, int x_end,
                          int y_end, const void *color_map, void *ctx)
{
    (void)ctx;
    g_rot_calls++;
    if (!s_rot_on || !s_shadow) {
        return esp_lcd_panel_draw_bitmap(panel, x_start, y_start, x_end, y_end, color_map);
    }
    /* 1) dio slike u sjenu */
    const int w = x_end - x_start;
    const uint16_t *src = color_map;
    for (int y = y_start; y < y_end; y++) {
        memcpy(&s_shadow[y * RW + x_start], src, (size_t)w * 2);
        src += w;
    }
    const lv_area_t a = { x_start, y_start, x_end - 1, y_end - 1 };
    if (!s_dirty_any) {
        s_dirty = a;
        s_dirty_any = true;
    } else {
        lv_area_join(&s_dirty, &s_dirty, &a);
    }
    if (!lv_display_flush_is_last(disp)) {
        return ESP_ERR_NOT_ALLOWED;   /* adapter odmah oslobadja medjuspremnik */
    }

    g_rot_frames++;
    /* 2) zakrenuti okvir promijenjenog dijela */
    const float cs = s_cos16 / 65536.0f, sn = s_sin16 / 65536.0f;
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    const float C = RW / 2.0f;
    const float px[4] = { (float)s_dirty.x1, (float)s_dirty.x2 + 1, (float)s_dirty.x1, (float)s_dirty.x2 + 1 };
    const float py[4] = { (float)s_dirty.y1, (float)s_dirty.y1, (float)s_dirty.y2 + 1, (float)s_dirty.y2 + 1 };
    for (int i = 0; i < 4; i++) {
        /* izlaz = R(-kut) * (izvor - C) + C (inverz uzorkovanja) */
        const float dx = px[i] - C, dy = py[i] - C;
        const float ox = C + dx * cs - dy * sn, oy = C + dx * sn + dy * cs;
        minx = fminf(minx, ox);
        maxx = fmaxf(maxx, ox);
        miny = fminf(miny, oy);
        maxy = fmaxf(maxy, oy);
    }
    s_dirty_any = false;
    int ox0 = LV_MAX(0, (int)floorf(minx) - 1) & ~1;
    int oy0 = LV_MAX(0, (int)floorf(miny) - 1) & ~1;
    int ox1 = LV_MIN(RW - 1, (int)ceilf(maxx) + 1) | 1;
    int oy1 = LV_MIN(RW - 1, (int)ceilf(maxy) + 1) | 1;
    if (ox1 >= RW) {
        ox1 = RW - 1;
    }
    if (oy1 >= RW) {
        oy1 = RW - 1;
    }
    const int ow = ox1 - ox0 + 1;

    /* 3) slanje u blokovima kroz oba LVGL medjuspremnika (dok se jedan salje, drugi se puni) */
    uint16_t *buf[2] = { disp->buf_1 ? (uint16_t *)disp->buf_1->data : (uint16_t *)color_map,
                         disp->buf_2 ? (uint16_t *)disp->buf_2->data : NULL };
    const uint32_t cap = disp->buf_1 ? disp->buf_1->data_size : (uint32_t)w * (y_end - y_start) * 2;
    int lines = (int)(cap / ((uint32_t)ow * 2));
    lines &= ~1;
    if (lines < 2) {
        return ESP_ERR_NOT_ALLOWED;
    }
    int bi = 0;
    bool pending = false;
    for (int y = oy0; y <= oy1; y += lines) {
        const int ye = LV_MIN(oy1, y + lines - 1);
        uint16_t *o = buf[bi];
        for (int yy = y; yy <= ye; yy++) {
            rot_row(o + (yy - y) * ow, ox0, ox1, yy);
        }
        if (pending) {
            wait_tx_done();
        }
        esp_lcd_panel_draw_bitmap(panel, ox0, y, ox1 + 1, ye + 1, o);
        pending = true;
        if (buf[1]) {
            bi ^= 1;
        } else {
            wait_tx_done();
            pending = false;
        }
    }
    if (pending) {
        wait_tx_done();
    }
    return ESP_ERR_NOT_ALLOWED;   /* sve poslano: adapter javlja LVGL-u da je gotovo */
}

/* Dodir: tocka na staklu -> tocka u nezakrenutoj slici (isto preslikavanje kao uzorkovanje) */
static void rot_touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    s_touch_orig(indev, data);
    if (!s_rot_on) {
        return;
    }
    const float C = RW / 2.0f, cs = s_cos16 / 65536.0f, sn = s_sin16 / 65536.0f;
    const float dx = data->point.x - C, dy = data->point.y - C;
    data->point.x = (int32_t)LV_CLAMP(0, lroundf(C + dx * cs + dy * sn), RW - 1);
    data->point.y = (int32_t)LV_CLAMP(0, lroundf(C + dy * cs - dx * sn), RW - 1);
}

void disp_set_rotation(int rot_x10)
{
    const float r = rot_x10 * (float)M_PI / 1800.0f;
    if (rot_x10 != 0 && !s_shadow) {
        s_shadow = heap_caps_calloc(RW * RW, 2, MALLOC_CAP_SPIRAM);
        if (!s_shadow) {
            ESP_LOGW(TAG, "nema memorije za rotaciju");
            g_rot_state = -1;
            return;
        }
    }
    s_cos16 = (int32_t)lroundf(cosf(r) * 65536.0f);
    s_sin16 = (int32_t)lroundf(sinf(r) * 65536.0f);
    s_rot_on = rot_x10 != 0;
    s_dirty_any = false;
    if (g_rot_state != -2) {
        g_rot_state = s_rot_on ? 1 : 0;
    }
    if (s_disp) {
        lv_obj_invalidate(lv_display_get_screen_active(s_disp));
        lv_obj_invalidate(lv_display_get_layer_top(s_disp));
    }
    ESP_LOGI(TAG, "Rotacija slike %d.%d st.", rot_x10 / 10, abs(rot_x10 % 10));
}

esp_err_t disp_power_off(void)
{
    if (!s_panel) {
        return ESP_ERR_INVALID_STATE;
    }
    disp_brightness_set(0);
    esp_lcd_panel_disp_on_off(s_panel, false);
    return esp_lcd_panel_disp_sleep(s_panel, true);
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
    s_disp = disp;
    static const esp_lv_adapter_draw_bitmap_callbacks_t rcb = { .custom_draw_bitmap = rot_draw };
    if (esp_lv_adapter_set_draw_bitmap_callbacks(disp, &rcb, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "rotacija: hook nije prijavljen");
        g_rot_state = -2;
    }
    {
        extern settings_t g_settings;
        disp_set_rotation(g_settings.rot_x10);
    }

    esp_lcd_touch_handle_t tp = NULL;
    if (bsp_touch_new(&cfg, &tp) == ESP_OK && tp) {
        const esp_lv_adapter_touch_config_t touch_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, tp);
        lv_indev_t *ti = esp_lv_adapter_register_touch(&touch_cfg);
        if (!ti) {
            ESP_LOGW(TAG, "touch register");
        } else {
            s_touch_orig = lv_indev_get_read_cb(ti);
            lv_indev_set_read_cb(ti, rot_touch_read);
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
