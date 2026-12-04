#include "ui.h"
#include "vdata.h"
#include "bright.h"
#include "settings.h"
#include "ui_custom.h"
#include "pulls.h"

#include <sys/stat.h>
#include "esp_log.h"
#include "bsp/esp-bsp.h"

static const char *TAG = "ui_boot";

volatile bool g_ui_ready;

/* Demo podaci o voznji dok ne spojimo CAN. */
static void pulls_tick(lv_timer_t *t)
{
    (void)t;
    pulls_step(50);
}

static void demo_tick(lv_timer_t *t)
{
    static uint32_t s_last;
    const uint32_t now = lv_tick_get();
    if (s_last != 0 && g_vdata.demo) {
        vdata_demo_update(lv_tick_diff(now, s_last));
    }
    s_last = now;
    (void)t;
}

typedef lv_obj_t *(*page_fn_t)(void);

/* Pozvati BEZ display locka: boot slika se prikaze odmah, ekrani se grade
 * jedan po jedan (izmedju LVGL normalno crta pa logo glatko izranja). */
void ui_start(void)
{
    const uint32_t t0 = lv_tick_get();

    /* 1) Crni boot ekran odmah */
    bsp_display_lock(-1);
    lv_obj_t *boot = lv_obj_create(NULL);
    lv_obj_remove_flag(boot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(boot, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(boot, LV_OPA_COVER, 0);
    lv_screen_load(boot);
    bright_init();
    bsp_display_unlock();

    pulls_init();

    /* 2) Svi ekrani se grade PRIJE animacije, da je nista ne prekida */
    static const page_fn_t makers[] = {
        ui_clock_create, ui_gauge_create, ui_temps_create, ui_intake_create, ui_edata_create,
        ui_fuel_create, ui_cyl_create, ui_perf_create, ui_gforce_create, ui_ghost_create,
        ui_gps_create, ui_map_create, ui_dyno_create, ui_toppulls_create, ui_exhaust_create,
    };
    enum { N = sizeof(makers) / sizeof(makers[0]) };
    lv_obj_t *pages[N];
    for (int i = 0; i < N; i++) {
        bsp_display_lock(-1);
        pages[i] = makers[i]();
        bsp_display_unlock();
    }

    bsp_display_lock(-1);
    ui_nav_init(pages, N);
    ui_custom_load_all();
    ui_nav_set_order(g_settings.order, g_settings.order_n);
    ui_bright_create();
    lv_timer_create(demo_tick, 33, NULL);
    lv_timer_create(pulls_tick, 50, NULL);
    ESP_LOGI(TAG, "Ekrani izgradjeni za %u ms", (unsigned)lv_tick_elaps(t0));

    /* 3) Animacija paljenja, pa odmah prvi ekran (bez skupog pretapanja) */
    const void *custom = NULL;
    struct stat st;
    if (stat(UI_BOOT_DATA_VFS, &st) == 0) {
        ESP_LOGI(TAG, "Boot slika s mobitela: %ld B", (long)st.st_size);
        custom = UI_BOOT_DATA_LVGL;
    } else if (stat(UI_BOOT_FILE_VFS, &st) == 0) {
        ESP_LOGI(TAG, "Boot slika: %s (%ld B)", UI_BOOT_FILE_VFS, (long)st.st_size);
        custom = UI_BOOT_FILE_LVGL;
    }
    ui_intro_start(boot, custom);
    lv_screen_load_anim(pages[ui_nav_first_id()], LV_SCREEN_LOAD_ANIM_NONE, 0, UI_BOOT_MS, true);
    g_ui_ready = true;
    bsp_display_unlock();
}
