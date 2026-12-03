#include "ui.h"
#include "bright.h"

/* Prelazak izmedu ekrana povlacenjem lijevo/desno, s tockicama na dnu.
 * Povlacenje prema dolje otvara svjetlinu. */

#define NAV_MAX_PAGES  12
#define NAV_ANIM_MS    200
#define DOT_SIZE       8
#define DOT_GAP        7
#define DOT_ACTIVE_W   20
#define DOT_Y          (-14)

static lv_obj_t *s_pages[NAV_MAX_PAGES];
static int s_count;
static int s_current;

static void dots_create(lv_obj_t *scr, int active, int total)
{
    /* Aktivna stranica je izduzena plava crtica, ostale male tockice */
    const int32_t width = (total - 1) * DOT_SIZE + DOT_ACTIVE_W + (total - 1) * DOT_GAP;
    int32_t x = -width / 2;
    for (int i = 0; i < total; i++) {
        const int32_t w = (i == active) ? DOT_ACTIVE_W : DOT_SIZE;
        lv_obj_t *d = lv_obj_create(scr);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, w, DOT_SIZE - 2);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(d, lv_color_hex(i == active ? 0x2E7BFF : 0x3A4152), 0);
        lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_align(d, LV_ALIGN_BOTTOM_MID, x + w / 2, DOT_Y);
        x += w + DOT_GAP;
    }
}

/* ---------- Brzi prijelaz ----------
 * Umjesto da LVGL u svakom koraku animacije iscrtava oba ekrana sa svim
 * elementima, jednom napravimo "fotografiju" trenutnog i sljedeceg ekrana
 * (snapshot u PSRAM) i pomicemo samo te dvije slike. Svaki korak je onda
 * samo kopiranje piksela, pa je animacija glatka i brza. */

#define SCR_W 466

static lv_obj_t *s_tr_scr;
static lv_obj_t *s_tr_a;
static lv_obj_t *s_tr_b;
static lv_draw_buf_t *s_buf_a;
static lv_draw_buf_t *s_buf_b;
static int s_tr_dir;
static int s_target = -1;

static bool tr_prepare(void)
{
    if (s_tr_scr) {
        return true;
    }
    s_buf_a = lv_draw_buf_create(SCR_W, SCR_W, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    s_buf_b = lv_draw_buf_create(SCR_W, SCR_W, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    if (!s_buf_a || !s_buf_b) {
        if (s_buf_a) {
            lv_draw_buf_destroy(s_buf_a);
        }
        if (s_buf_b) {
            lv_draw_buf_destroy(s_buf_b);
        }
        s_buf_a = s_buf_b = NULL;
        return false;
    }
    s_tr_scr = lv_obj_create(NULL);
    lv_obj_remove_flag(s_tr_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_tr_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tr_scr, LV_OPA_COVER, 0);
    s_tr_a = lv_image_create(s_tr_scr);
    s_tr_b = lv_image_create(s_tr_scr);
    return true;
}

static void tr_exec(void *var, int32_t v)
{
    (void)var;
    lv_obj_set_x(s_tr_a, -s_tr_dir * v);
    lv_obj_set_x(s_tr_b, s_tr_dir * (SCR_W - v));
}

static void tr_done(lv_anim_t *a)
{
    (void)a;
    lv_screen_load(s_pages[s_target]);
    s_target = -1;
}

static void go_to(int idx, int dir)
{
    if (idx < 0 || idx >= s_count || idx == s_current || s_target >= 0) {
        return;
    }
    lv_obj_t *from = s_pages[s_current];
    lv_obj_t *to = s_pages[idx];
    s_current = idx;

    if (!tr_prepare() ||
        lv_snapshot_take_to_draw_buf(from, LV_COLOR_FORMAT_RGB565, s_buf_a) != LV_RESULT_OK ||
        lv_snapshot_take_to_draw_buf(to, LV_COLOR_FORMAT_RGB565, s_buf_b) != LV_RESULT_OK) {
        /* rezerva: obicna LVGL animacija */
        lv_screen_load_anim(to, dir > 0 ? LV_SCREEN_LOAD_ANIM_MOVE_LEFT : LV_SCREEN_LOAD_ANIM_MOVE_RIGHT,
                            NAV_ANIM_MS, 0, false);
        return;
    }

    lv_image_set_src(s_tr_a, NULL);
    lv_image_set_src(s_tr_b, NULL);
    lv_image_set_src(s_tr_a, s_buf_a);
    lv_image_set_src(s_tr_b, s_buf_b);
    s_tr_dir = dir;
    tr_exec(NULL, 0);
    s_target = idx;
    lv_screen_load(s_tr_scr);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_tr_scr);
    lv_anim_set_exec_cb(&a, tr_exec);
    lv_anim_set_values(&a, 0, SCR_W);
    lv_anim_set_duration(&a, NAV_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, tr_done);
    lv_anim_start(&a);
}

void ui_nav_step(int delta)
{
    go_to(s_current + delta, delta > 0 ? 1 : -1);
}

static void gesture_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) {
        go_to(s_current + 1, 1);
    } else if (dir == LV_DIR_RIGHT) {
        go_to(s_current - 1, -1);
    } else if (dir == LV_DIR_BOTTOM) {
        ui_bright_show(); /* povlacenje prema dolje: svjetlina */
    }
}

void ui_nav_init(lv_obj_t *const *pages, int count)
{
    s_count = count > NAV_MAX_PAGES ? NAV_MAX_PAGES : count;
    s_current = 0;
    for (int i = 0; i < s_count; i++) {
        s_pages[i] = pages[i];
        dots_create(pages[i], i, s_count);
        lv_obj_add_event_cb(pages[i], gesture_cb, LV_EVENT_GESTURE, NULL);
    }
}
