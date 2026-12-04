#include "ui_theme.h"

#include <math.h>
#include <stdlib.h>

#define DEG2RAD (3.14159265f / 180.0f)

void ui_tick_place(lv_obj_t *l, lv_point_precise_t pts[2], float deg,
                   int32_t r_in, int32_t r_out, int32_t width)
{
    const float s = sinf(deg * DEG2RAD);
    const float c = cosf(deg * DEG2RAD);
    const int32_t x1 = UI_CX + (int32_t)lroundf(r_in * s);
    const int32_t y1 = UI_CY - (int32_t)lroundf(r_in * c);
    const int32_t x2 = UI_CX + (int32_t)lroundf(r_out * s);
    const int32_t y2 = UI_CY - (int32_t)lroundf(r_out * c);
    const int32_t pad = width / 2 + 2;
    const int32_t minx = (x1 < x2 ? x1 : x2) - pad;
    const int32_t miny = (y1 < y2 ? y1 : y2) - pad;
    const int32_t maxx = (x1 > x2 ? x1 : x2) + pad;
    const int32_t maxy = (y1 > y2 ? y1 : y2) + pad;

    pts[0].x = x1 - minx;
    pts[0].y = y1 - miny;
    pts[1].x = x2 - minx;
    pts[1].y = y2 - miny;
    lv_line_set_points(l, pts, 2);
    lv_obj_set_pos(l, minx, miny);
    lv_obj_set_size(l, maxx - minx + 1, maxy - miny + 1);
}

lv_obj_t *ui_tick(lv_obj_t *parent, lv_point_precise_t pts[2], float deg,
                  int32_t r_in, int32_t r_out, int32_t width, uint32_t color)
{
    lv_obj_t *l = lv_line_create(parent);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_rounded(l, false, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    ui_tick_place(l, pts, deg, r_in, r_out, width);
    return l;
}

/* ---------- Prsten ---------- */

static float seg_pos(const ui_ring_t *r, int i)
{
    return (i + 0.5f) / r->count;
}

static lv_color_t ring_color(const ui_ring_t *r, int i, int state)
{
    const float pos = seg_pos(r, i);
    const bool red = pos >= r->red_from;
    if (state == 0) {
        return lv_color_hex(red ? UI_RED_OFF : UI_BLUE_OFF);
    }
    if (state == 2) { /* vodeci segment: uzaren, gotovo bijel */
        return lv_color_mix(lv_color_hex(0xFFFFFF), lv_color_hex(red ? 0xFF5A3C : UI_ICE), 170);
    }
    if (red) {
        /* crvena zona: od narancasto-crvene do ciste crvene */
        const float k = r->red_from < 1.0f ? (pos - r->red_from) / (1.0f - r->red_from) : 1.0f;
        return lv_color_mix(lv_color_hex(0xFF1E1E), lv_color_hex(0xFF5A2A), (lv_opa_t)(255.0f * k));
    }
    /* plava: led -> R32 plava -> duboka */
    const float k = r->red_from < 1.0f ? pos / r->red_from : pos;
    if (k < 0.5f) {
        return lv_color_mix(lv_color_hex(UI_BLUE), lv_color_hex(UI_ICE), (lv_opa_t)(255.0f * k * 2.0f));
    }
    return lv_color_mix(lv_color_hex(0x1E56E6), lv_color_hex(UI_BLUE), (lv_opa_t)(255.0f * (k - 0.5f) * 2.0f));
}

void ui_ring_create(ui_ring_t *r, lv_obj_t *parent, int count, float start_deg, float span_deg,
                    int32_t r_in, int32_t r_out, int32_t width, float red_from, bool glow)
{
    if (count > UI_RING_MAX_SEG) {
        count = UI_RING_MAX_SEG;
    }
    r->count = count;
    r->red_from = red_from;
    r->glow = NULL;
    r->glow_red = false;

    if (glow) {
        /* lv_arc: 0 stupnjeva je desno, kutevi rastu u smjeru kazaljke; nas 0 je gore */
        const int32_t d = 2 * (r_out + 6);
        r->glow = lv_arc_create(parent);
        lv_obj_remove_style_all(r->glow);
        lv_obj_set_size(r->glow, d, d);
        lv_obj_center(r->glow);
        /* luk pocinje na manjem kutu; kod negativnog raspona puni se s kraja (REVERSE) */
        float a0 = start_deg;
        if (span_deg < 0) {
            a0 = start_deg + span_deg;
            lv_arc_set_mode(r->glow, LV_ARC_MODE_REVERSE);
        }
        int32_t rot = (int32_t)lroundf(a0 - 90.0f);
        while (rot < 0) {
            rot += 360;
        }
        lv_arc_set_rotation(r->glow, rot % 360);
        lv_arc_set_bg_angles(r->glow, 0, (lv_value_precise_t)fabsf(span_deg));
        lv_arc_set_range(r->glow, 0, 1000);
        lv_arc_set_value(r->glow, 0);
        lv_obj_set_style_arc_width(r->glow, r_out - r_in + 14, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(r->glow, lv_color_hex(UI_BLUE), LV_PART_INDICATOR);
        lv_obj_set_style_arc_opa(r->glow, g_theme.glow, LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(r->glow, false, LV_PART_INDICATOR);
        lv_obj_set_style_arc_opa(r->glow, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_remove_flag(r->glow, LV_OBJ_FLAG_CLICKABLE);
    }

    for (int i = 0; i < count; i++) {
        const float deg = start_deg + span_deg * (i + 0.5f) / count;
        r->obj[i] = ui_tick(parent, r->pts[i], deg, r_in, r_out, width, 0);
        lv_obj_set_style_line_color(r->obj[i], ring_color(r, i, 0), 0);
        r->state[i] = 0;
    }
}

void ui_ring_std(ui_ring_t *r, lv_obj_t *parent, float red_from)
{
    if (g_theme.ring_style == 1) {
        /* puni luk: segmenti se dodiruju (bez razmaka) */
        ui_ring_create(r, parent, 72, UI_ARC_START, UI_ARC_SPAN, UI_SEG_R_IN, UI_SEG_R_OUT, 15, red_from, true);
    } else {
        ui_ring_create(r, parent, g_theme.seg_n, UI_ARC_START, UI_ARC_SPAN, UI_SEG_R_IN, UI_SEG_R_OUT, UI_SEG_W,
                       red_from, true);
    }
}

void ui_ring_set(ui_ring_t *r, float frac)
{
    if (frac < 0.0f) {
        frac = 0.0f;
    } else if (frac > 1.0f) {
        frac = 1.0f;
    }
    const int lit = (int)lroundf(frac * r->count);
    for (int i = 0; i < r->count; i++) {
        const int8_t want = (i < lit) ? ((i == lit - 1) ? 2 : 1) : 0;
        if (r->state[i] == want) {
            continue;
        }
        r->state[i] = want;
        lv_obj_set_style_line_color(r->obj[i], ring_color(r, i, want), 0);
    }
    if (r->glow) {
        lv_arc_set_value(r->glow, (int32_t)lroundf((float)lit / r->count * 1000.0f));
        const bool red = lit > 0 && seg_pos(r, lit - 1) >= r->red_from;
        if (red != r->glow_red) {
            r->glow_red = red;
            lv_obj_set_style_arc_color(r->glow, lv_color_hex(red ? UI_RED : UI_BLUE), LV_PART_INDICATOR);
        }
    }
}

/* ---------- Tekst i elementi ---------- */

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color,
                   const char *txt, int32_t dx, int32_t dy)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, txt);
    lv_obj_align(l, LV_ALIGN_CENTER, dx, dy);
    return l;
}

static lv_obj_t *ring_obj(lv_obj_t *parent, int32_t d, int32_t bw, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(o, bw, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(color), 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(o);
    return o;
}

lv_obj_t *ui_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    /* Rub: tamni metal s tankim odsjajem iznutra */
    ring_obj(scr, 466, 4, 0x141A27);
    ring_obj(scr, 458, 1, 0x232D42);
    return scr;
}

lv_obj_t *ui_title(lv_obj_t *scr, const char *icon, const char *text)
{
    lv_obj_t *l = lv_label_create(scr);
    lv_obj_set_style_text_font(l, &font_txt_b, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(UI_BLUE), 0);
    lv_obj_set_style_text_letter_space(l, 2, 0);
    lv_label_set_text_fmt(l, "%s  %s", icon, text);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, UI_TITLE_Y);
    return l;
}

lv_obj_t *ui_chip(lv_obj_t *parent, int32_t dx, int32_t dy, int32_t w, int32_t h,
                  const lv_font_t *font, const char *text)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_radius(c, h / 2, 0);
    lv_obj_set_style_border_width(c, 2, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(c, LV_ALIGN_CENTER, dx, dy);
    lv_obj_t *l = lv_label_create(c);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_letter_space(l, 1, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    ui_chip_style(c, UI_TEXT, UI_PANEL, LV_OPA_COVER, UI_PANEL_EDGE);
    return c;
}

void ui_chip_style(lv_obj_t *chip, uint32_t text_color, uint32_t bg, lv_opa_t bg_opa, uint32_t border)
{
    lv_obj_set_style_bg_color(chip, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(chip, bg_opa, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(border), 0);
    lv_obj_set_style_text_color(ui_chip_label(chip), lv_color_hex(text_color), 0);
}

lv_obj_t *ui_chip_label(lv_obj_t *chip)
{
    return lv_obj_get_child(chip, 0);
}

lv_obj_t *ui_stat(lv_obj_t *parent, int32_t dx, int32_t dy, const char *icon, const char *name)
{
    lv_obj_t *v = ui_label(parent, &font_num_m, UI_TEXT, "--", dx, dy);
    lv_obj_t *n = lv_label_create(parent);
    lv_obj_set_style_text_font(n, &font_txt, 0);
    lv_obj_set_style_text_color(n, lv_color_hex(UI_SUB), 0);
    lv_obj_set_style_text_letter_space(n, 1, 0);
    lv_label_set_recolor(n, true);
    lv_label_set_text_fmt(n, "#%06lX %s#  %s", (unsigned long)UI_BLUE, icon, name);
    lv_obj_align(n, LV_ALIGN_CENTER, dx, dy + 28);
    return v;
}

lv_obj_t *ui_hline(lv_obj_t *parent, int32_t dx, int32_t dy, int32_t w, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, 1);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(o, LV_ALIGN_CENTER, dx, dy);
    return o;
}

void ui_fmt_fixed(char *buf, size_t n, float v, int decimals, bool plus_sign)
{
    int scale = 1;
    for (int i = 0; i < decimals; i++) {
        scale *= 10;
    }
    long iv = lroundf(v * scale);
    const char *sign = "";
    if (iv < 0) {
        sign = "-";
        iv = -iv;
    } else if (plus_sign && iv > 0) {
        sign = "+";
    }
    if (decimals == 0) {
        lv_snprintf(buf, n, "%s%ld", sign, iv);
    } else {
        lv_snprintf(buf, n, "%s%ld.%0*ld", sign, iv / scale, decimals, iv % scale);
    }
}
