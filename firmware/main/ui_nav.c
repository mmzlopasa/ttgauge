#include "ui.h"
#include "bright.h"

/* Prelazak izmedu ekrana povlacenjem lijevo/desno, s tockicama na dnu.
 * Povlacenje prema dolje otvara svjetlinu. Poredak i skrivanje ekrana
 * postavlja aplikacija na mobitelu (ui_nav_set_order). */

#define NAV_MAX_PAGES  UI_ID_MAX
#define NAV_ANIM_MS    200
#define DOT_SIZE       8
#define DOT_GAP        7
#define DOT_ACTIVE_W   20
#define DOT_Y          (-14)

static lv_obj_t *s_pages[NAV_MAX_PAGES];   /* po ID-u ekrana */
static lv_obj_t *s_dotbox[NAV_MAX_PAGES];  /* spremnik tockica na svakom ekranu */
static uint8_t s_order[NAV_MAX_PAGES];      /* vidljivi ekrani redom (ID-evi) */
static int s_order_n;
static int s_current;                       /* pozicija u s_order */

static void dots_build(int id, int pos)
{
    lv_obj_t *box = s_dotbox[id];
    if (!box) {
        return;
    }
    lv_obj_clean(box);
    if (pos < 0) {
        return; /* skriveni ekran nema tockice */
    }
    const int total = s_order_n;
    const int32_t width = (total - 1) * DOT_SIZE + DOT_ACTIVE_W + (total - 1) * DOT_GAP;
    lv_obj_set_size(box, width, DOT_SIZE);
    int32_t x = 0;
    for (int i = 0; i < total; i++) {
        const int32_t w = (i == pos) ? DOT_ACTIVE_W : DOT_SIZE;
        lv_obj_t *d = lv_obj_create(box);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, w, DOT_SIZE - 2);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(d, lv_color_hex(i == pos ? 0x2E7BFF : 0x3A4152), 0);
        lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(d, x, 1);
        x += w + DOT_GAP;
    }
}

static int pos_of(int id)
{
    for (int i = 0; i < s_order_n; i++) {
        if (s_order[i] == id) {
            return i;
        }
    }
    return -1;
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
    lv_screen_load(s_pages[s_order[s_target]]);
    s_target = -1;
}

static void go_to(int idx, int dir)
{
    if (idx < 0 || idx >= s_order_n || idx == s_current || s_target >= 0) {
        return;
    }
    lv_obj_t *from = s_pages[s_order[s_current]];
    lv_obj_t *to = s_pages[s_order[idx]];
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

static void page_attach(int id, lv_obj_t *scr)
{
    s_pages[id] = scr;
    s_dotbox[id] = lv_obj_create(scr);
    lv_obj_remove_style_all(s_dotbox[id]);
    lv_obj_remove_flag(s_dotbox[id], LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(s_dotbox[id], LV_ALIGN_BOTTOM_MID, 0, DOT_Y + DOT_SIZE / 2 - 2);
    lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, NULL);
}

static void dots_all(void)
{
    for (int id = 0; id < NAV_MAX_PAGES; id++) {
        dots_build(id, pos_of(id));
    }
}

void ui_nav_init(lv_obj_t *const *pages, int count)
{
    if (count > UI_PAGE_COUNT) {
        count = UI_PAGE_COUNT;
    }
    s_current = 0;
    s_order_n = count;
    for (int i = 0; i < count; i++) {
        s_order[i] = (uint8_t)i;
        page_attach(i, pages[i]);
    }
    dots_all();
}

void ui_nav_register(int id, lv_obj_t *scr, bool show)
{
    if (id < 0 || id >= NAV_MAX_PAGES || !scr || s_pages[id]) {
        return;
    }
    page_attach(id, scr);
    if (show && s_order_n < NAV_MAX_PAGES) {
        s_order[s_order_n++] = (uint8_t)id;
    }
    dots_all();
}

lv_obj_t *ui_nav_page(int id)
{
    return (id >= 0 && id < NAV_MAX_PAGES) ? s_pages[id] : NULL;
}

void ui_nav_unregister(int id)
{
    if (id < 0 || id >= NAV_MAX_PAGES || !s_pages[id]) {
        return;
    }
    /* makni iz redoslijeda; ako je prikazan, prebaci na prvi drugi ekran */
    uint8_t ids[NAV_MAX_PAGES];
    int n = 0;
    for (int i = 0; i < s_order_n; i++) {
        if (s_order[i] != id) {
            ids[n++] = s_order[i];
        }
    }
    if (n == 0) {
        ids[n++] = 0;
    }
    if (s_target >= 0 && s_tr_scr) {
        lv_anim_delete(s_tr_scr, NULL);
        s_target = -1;
    }
    if (lv_screen_active() == s_pages[id] || lv_screen_active() == s_tr_scr) {
        lv_screen_load(s_pages[ids[0]]);
    }
    s_pages[id] = NULL;
    s_dotbox[id] = NULL;
    ui_nav_set_order(ids, n);
    if (lv_screen_active() == s_pages[ids[0]]) {
        s_current = 0;
    }
}

void ui_nav_set_order(const uint8_t *ids, int n)
{
    uint8_t tmp[NAV_MAX_PAGES];
    bool used[NAV_MAX_PAGES] = {false};
    int m = 0;
    for (int i = 0; i < n && m < NAV_MAX_PAGES; i++) {
        if (ids[i] < NAV_MAX_PAGES && s_pages[ids[i]] && !used[ids[i]]) {
            used[ids[i]] = true;
            tmp[m++] = ids[i];
        }
    }
    if (m == 0) {
        tmp[m++] = 0; /* bar jedan ekran mora ostati */
    }
    const int cur_id = s_order_n ? s_order[s_current] : 0;
    for (int i = 0; i < m; i++) {
        s_order[i] = tmp[i];
    }
    s_order_n = m;
    dots_all();
    const int p = pos_of(cur_id);
    if (p >= 0) {
        s_current = p;
    } else {
        s_current = 0;
        if (s_target < 0 && cur_id < NAV_MAX_PAGES && s_pages[cur_id] && lv_screen_active() == s_pages[cur_id]) {
            lv_screen_load(s_pages[s_order[0]]);
        }
    }
}

int ui_nav_get_order(uint8_t *ids)
{
    for (int i = 0; i < s_order_n; i++) {
        ids[i] = s_order[i];
    }
    return s_order_n;
}

void ui_nav_goto_id(int id)
{
    const int p = pos_of(id);
    if (p < 0 || p == s_current) {
        return;
    }
    go_to(p, p > s_current ? 1 : -1);
}

int ui_nav_current_id(void)
{
    return s_order_n ? s_order[s_current] : 0;
}

int ui_nav_first_id(void)
{
    return s_order_n ? s_order[0] : 0;
}

void ui_nav_jump_id(int id)
{
    const int p = pos_of(id);
    if (p < 0 || s_target >= 0) {
        return;
    }
    s_current = p;
    lv_screen_load(s_pages[id]);
}
