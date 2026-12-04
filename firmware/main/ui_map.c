#include "ui.h"
#include "ui_theme.h"
#include "gps.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"

/* KARTA: okrugli "radar" s pravim GPS polozajem. Karta se okrece prema smjeru
 * voznje, a zumira se s brzinom (sporo = blizu, brzo = sire).
 * Karta je JEDNA datoteka na SD kartici: /sdcard/ttmap-hr.bin (tools/map/render.py):
 * zaglavlje, sortirani indeks plocica (z,x,y -> pomak, duljina) i podaci. */

static const char *TAG = "map";

#define W           466
#define R           233
#define PLAYER_DY   70          /* igrac je malo ispod sredine, vidi se vise naprijed */
#define CACHE_N     16
#define FRAME_MS    100
#define ZMIN        7
#define ZMAX        15
#define BG565       0x39E8      /* boja kopna (siva) kad nema plocice */
#define ARROW565    0xFB40      /* narancasta strelica */

typedef struct {
    int z, x, y;
    uint16_t *px;
    bool missing;
    uint32_t used;
} tile_t;

static tile_t s_cache[CACHE_N];
static uint32_t s_clock;
static uint8_t *s_file;         /* medjuspremnik za citanje .tt */
static lv_draw_buf_t *s_fb;
static lv_obj_t *s_scr;
static lv_obj_t *s_img;
static lv_obj_t *s_north;
static lv_obj_t *s_status;
static lv_obj_t *s_speed;
static bool s_have_map;
static uint32_t s_map_check;

static FILE *s_arch;
static uint32_t s_count;
static long s_data0;

static const char *const MAP_FILES[] = { "/sdcard/ttmap-hr.bin", "/sdcard/ttmap.bin", "/sdcard/ttmap-test.bin" };

static bool arch_open(void)
{
    if (s_arch) {
        return true;
    }
    for (size_t i = 0; i < sizeof(MAP_FILES) / sizeof(MAP_FILES[0]); i++) {
        FILE *f = fopen(MAP_FILES[i], "rb");
        if (!f) {
            continue;
        }
        uint8_t h[12];
        if (fread(h, 1, 12, f) == 12 && memcmp(h, "TTMAP1", 6) == 0) {
            s_arch = f;
            s_count = h[8] | (h[9] << 8) | (h[10] << 16) | ((uint32_t)h[11] << 24);
            s_data0 = 12 + 16L * (long)s_count;
            ESP_LOGI(TAG, "Karta %s: %lu plocica", MAP_FILES[i], (unsigned long)s_count);
            return true;
        }
        fclose(f);
    }
    return false;
}

/* binarno pretrazivanje indeksa; vraca duljinu (0 = nema) i pomak */
static uint32_t arch_find(int z, int x, int y, uint32_t *off)
{
    if (!s_arch || x < 0 || y < 0) {
        return 0;
    }
    const uint64_t want = ((uint64_t)z << 32) | ((uint64_t)x << 16) | (uint64_t)y;
    uint32_t lo = 0, hi = s_count;
    uint8_t e[16];
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (fseek(s_arch, 12 + 16L * (long)mid, SEEK_SET) != 0 || fread(e, 1, 16, s_arch) != 16) {
            return 0;
        }
        const uint64_t k = ((uint64_t)e[0] << 32) | ((uint64_t)(e[2] | (e[3] << 8)) << 16) | (uint64_t)(e[4] | (e[5] << 8));
        if (k == want) {
            *off = e[8] | (e[9] << 8) | (e[10] << 16) | ((uint32_t)e[11] << 24);
            return e[12] | (e[13] << 8) | (e[14] << 16) | ((uint32_t)e[15] << 24);
        }
        if (k < want) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

static double s_lat = 45.8131, s_lon = 15.9775;   /* Zagreb dok nema GPS-a */
static float s_course;

/* ---------- Plocice ---------- */

static bool tile_decode(const uint8_t *d, size_t n, uint16_t *out)
{
    if (n < 4 || d[0] != 'T' || d[1] != 'T') {
        return false;
    }
    const int nc = d[2];
    if (nc == 0 || 4 + nc * 2 > (int)n) {
        return false;
    }
    uint16_t pal[256];
    for (int i = 0; i < nc; i++) {
        pal[i] = (uint16_t)(d[4 + 2 * i] | (d[5 + 2 * i] << 8));
    }
    size_t p = 4 + nc * 2;
    int o = 0;
    while (p + 1 < n && o < 256 * 256) {
        int run = d[p];
        const uint16_t c = pal[d[p + 1] < nc ? d[p + 1] : 0];
        p += 2;
        while (run-- > 0 && o < 256 * 256) {
            out[o++] = c;
        }
    }
    while (o < 256 * 256) {
        out[o++] = BG565;
    }
    return true;
}

static tile_t *tile_get(int z, int x, int y)
{
    tile_t *lru = &s_cache[0];
    for (int i = 0; i < CACHE_N; i++) {
        tile_t *t = &s_cache[i];
        if (t->used && t->z == z && t->x == x && t->y == y) {
            t->used = ++s_clock;
            return t;
        }
        if (t->used < lru->used) {
            lru = t;
        }
    }
    tile_t *t = lru;
    t->z = z;
    t->x = x;
    t->y = y;
    t->used = ++s_clock;
    t->missing = true;

    uint32_t off = 0;
    uint32_t len = arch_find(z, x, y, &off);
    if (len == 0 || len > 140 * 1024 || fseek(s_arch, s_data0 + (long)off, SEEK_SET) != 0) {
        return t;
    }
    const size_t n = fread(s_file, 1, len, s_arch);
    if (!t->px) {
        t->px = malloc(256 * 256 * 2);
    }
    if (t->px && tile_decode(s_file, n, t->px)) {
        t->missing = false;
    }
    return t;
}

/* ---------- Projekcija ---------- */

static double lon2x(double lon, int z)
{
    return (lon + 180.0) / 360.0 * 256.0 * (double)(1 << z);
}

static double lat2y(double lat, int z)
{
    const double s = sin(lat * M_PI / 180.0);
    return (0.5 - log((1 + s) / (1 - s)) / (4 * M_PI)) * 256.0 * (double)(1 << z);
}

/* ---------- Crtanje ---------- */

static void fill_tri(uint16_t *fb, int stride, float x0, float y0, float x1, float y1, float x2, float y2, uint16_t col)
{
    const int minx = (int)floorf(fminf(x0, fminf(x1, x2)));
    const int maxx = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
    const int miny = (int)floorf(fminf(y0, fminf(y1, y2)));
    const int maxy = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
    const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (fabsf(area) < 0.01f) {
        return;
    }
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area;
            const float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 >= 0 && w1 >= 0 && w2 >= 0 && x >= 0 && x < W && y >= 0 && y < W) {
                fb[y * stride + x] = col;
            }
        }
    }
}

static void draw_player(uint16_t *fb, int stride, bool fix)
{
    const float cx = R, cy = R + PLAYER_DY;
    const uint16_t edge = 0x0000;
    const uint16_t body = fix ? ARROW565 : 0x8C71;  /* narancasta / siva dok nema GPS-a */
    /* obrub (malo veci) pa tijelo */
    fill_tri(fb, stride, cx, cy - 19, cx - 14, cy + 14, cx, cy + 7, edge);
    fill_tri(fb, stride, cx, cy - 19, cx, cy + 7, cx + 14, cy + 14, edge);
    fill_tri(fb, stride, cx, cy - 15, cx - 11, cy + 11, cx, cy + 5, body);
    fill_tri(fb, stride, cx, cy - 15, cx, cy + 5, cx + 11, cy + 11, body);
}

static void render(double lat, double lon, float course_deg, float speed)
{
    uint16_t *fb = (uint16_t *)s_fb->data;
    const int stride = s_fb->header.stride / 2;

    /* zum prema brzini: 0 km/h ~ z16, 150 km/h ~ z13.5 */
    float sp = speed < 0 ? 0 : speed;
    float zf = 16.0f - fminf(sp / 60.0f, 2.5f);
    int zt = (int)floorf(zf);
    if (zt > ZMAX) {
        zt = ZMAX;
    }
    double cx = lon2x(lon, zt), cy = lat2y(lat, zt);
    /* ako nema detaljne plocice ovdje, uzmi manju razinu (vise rastegnutu) */
    while (zt > ZMIN && tile_get(zt, (int)(cx / 256), (int)(cy / 256))->missing) {
        zt--;
        cx = lon2x(lon, zt);
        cy = lat2y(lat, zt);
    }
    const float s = powf(2.0f, zf - zt);     /* piksela zaslona po pikselu plocice */
    const float th = course_deg * (float)M_PI / 180.0f;
    const float ct = cosf(th) / s, st = sinf(th) / s;

    /* fiksni zarez 16.16 */
    const int32_t dxx = (int32_t)(ct * 65536), dxy = (int32_t)(st * 65536);
    tile_t *last = NULL;
    int ltx = -1, lty = -1;
    for (int j = 0; j < W; j++) {
        uint16_t *row = fb + j * stride;
        const int dyc = j - R;
        const int half = (int)sqrtf((float)(R * R - dyc * dyc));
        const int i0 = R - half, i1 = R + half;
        const float dy = (float)(j - (R + PLAYER_DY));
        const float dx0 = (float)(i0 - R);
        int64_t wx = (int64_t)((cx + (dx0 * ct - dy * st)) * 65536.0);
        int64_t wy = (int64_t)((cy + (dx0 * st + dy * ct)) * 65536.0);
        for (int i = i0; i <= i1; i++) {
            const int px = (int)(wx >> 16), py = (int)(wy >> 16);
            const int tx = px >> 8, ty = py >> 8;
            if (tx != ltx || ty != lty) {
                last = tile_get(zt, tx, ty);
                ltx = tx;
                lty = ty;
            }
            row[i] = last->missing ? BG565 : last->px[((py & 255) << 8) | (px & 255)];
            wx += dxx;
            wy += dxy;
        }
    }
    draw_player(fb, stride, g_gps.fix);
}

/* ---------- Ekran ---------- */

static float ang_lerp(float a, float b, float k)
{
    float d = fmodf(b - a + 540.0f, 360.0f) - 180.0f;
    return fmodf(a + d * k + 360.0f, 360.0f);
}

static void frame_cb(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr) {
        return; /* crtaj samo kad je karta na zaslonu */
    }
    const uint32_t now = lv_tick_get();
    if (now - s_map_check > 5000 || s_map_check == 0) {
        s_have_map = arch_open();
        s_map_check = now;
    }

    if (g_gps.fix) {
        s_lat += (g_gps.lat - s_lat) * 0.35;
        s_lon += (g_gps.lon - s_lon) * 0.35;
        s_course = ang_lerp(s_course, g_gps.course, 0.25f);
    }
    /* crtaj samo kad se nesto promijenilo (manje posla, hladniji cip) */
    static double l_lat, l_lon;
    static float l_course = -1;
    static bool l_fix, l_map;
    if (fabs(s_lat - l_lat) > 1e-7 || fabs(s_lon - l_lon) > 1e-7 || fabsf(s_course - l_course) > 0.2f ||
        l_fix != g_gps.fix || l_map != s_have_map) {
        l_lat = s_lat;
        l_lon = s_lon;
        l_course = s_course;
        l_fix = g_gps.fix;
        l_map = s_have_map;
        render(s_lat, s_lon, s_course, g_gps.fix ? g_gps.speed_kmh : 0);
        lv_obj_invalidate(s_img);
    }

    /* sjever na rubu */
    const float a = -s_course * (float)M_PI / 180.0f;
    lv_obj_align(s_north, LV_ALIGN_CENTER, (int32_t)lroundf(206 * sinf(a)), (int32_t)lroundf(-206 * cosf(a)));

    if (!s_have_map) {
        lv_label_set_text(s_status, "COPY ttmap-hr.bin TO SD");
    } else if (!g_gps.present) {
        lv_label_set_text(s_status, IC_TARGET "  NO GPS MODULE");
    } else if (!g_gps.fix) {
        lv_label_set_text_fmt(s_status, IC_TARGET "  SEARCHING  %d SAT", g_gps.sats);
    } else {
        lv_label_set_text(s_status, "");
    }
    if (lv_label_get_text(s_status)[0]) {
        lv_obj_remove_flag(s_status, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_status, LV_OBJ_FLAG_HIDDEN);   /* prazna oznaka se ne crta */
    }
    lv_label_set_text_fmt(s_speed, "%d", (int)lroundf(g_gps.fix ? g_gps.speed_kmh : 0));
}

lv_obj_t *ui_map_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);

    s_file = malloc(140 * 1024);
    s_fb = lv_draw_buf_create(W, W, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    if (!s_file || !s_fb) {
        ESP_LOGE(TAG, "Nema memorije za kartu");
        ui_label(s_scr, &font_txt_b, UI_RED, "MAP: NO MEMORY", 0, 0);
        return s_scr;
    }
    memset(s_fb->data, 0, s_fb->data_size);

    s_img = lv_image_create(s_scr);
    lv_image_set_src(s_img, s_fb);
    lv_obj_center(s_img);

    /* rub kao na ostalim ekranima */
    lv_obj_t *ring = lv_obj_create(s_scr);
    lv_obj_remove_style_all(ring);
    lv_obj_set_size(ring, W, W);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring, 10, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(0x0B0F16), 0);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(ring);
    lv_obj_t *ring2 = lv_obj_create(s_scr);
    lv_obj_remove_style_all(ring2);
    lv_obj_set_size(ring2, W - 20, W - 20);
    lv_obj_set_style_radius(ring2, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring2, 2, 0);
    lv_obj_set_style_border_color(ring2, lv_color_hex(UI_BLUE_DEEP), 0);
    lv_obj_remove_flag(ring2, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(ring2);

    s_north = ui_label(s_scr, &font_txt_b, UI_RED, "N", 0, -206);

    s_status = ui_label(s_scr, &font_txt_b, UI_TEXT, "", 0, -120);
    lv_obj_set_style_bg_color(s_status, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_status, LV_OPA_70, 0);
    lv_obj_set_style_pad_hor(s_status, 10, 0);
    lv_obj_set_style_radius(s_status, 10, 0);

    s_speed = ui_label(s_scr, &font_num_m, UI_TEXT, "0", 0, 160);
    lv_obj_set_style_bg_color(s_speed, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_speed, LV_OPA_60, 0);
    lv_obj_set_style_pad_hor(s_speed, 10, 0);
    lv_obj_set_style_radius(s_speed, 10, 0);
    lv_obj_t *u = ui_label(s_scr, &font_txt, UI_SUB, "KM/H", 0, 186);
    lv_obj_set_style_text_letter_space(u, 2, 0);

    lv_timer_create(frame_cb, FRAME_MS, NULL);
    return s_scr;
}
