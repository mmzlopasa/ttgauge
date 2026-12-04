#include "ui.h"
#include "ui_theme.h"
#include "pulls.h"

#include <stdio.h>
#include <stdlib.h>

/* TOP PULLS: 10 najjacih poteza (po snazi). Svaki red: mjesto, snaga, raspon
 * okretaja i brzine, brzina u mjenjacu, najvise povuceno paljenje.
 * Popis se lista gore-dolje; lijevo-desno i dalje mijenja ekrane. */

#define UPDATE_MS 300
#define ROW_W 300
#define ROW_H 58

static lv_obj_t *s_scr;
static lv_obj_t *s_list;
static lv_obj_t *s_empty;
static lv_obj_t *s_row[PULL_TOP];
static lv_obj_t *s_rank[PULL_TOP], *s_main[PULL_TOP], *s_sub[PULL_TOP], *s_gear[PULL_TOP];
static uint32_t s_seen = (uint32_t)-1;

static const uint32_t RANK_COL[3] = { 0xFFC83D, 0xC9D2E0, 0xE08A4F };   /* zlato, srebro, bronca */

static void build_row(int i)
{
    lv_obj_t *r = lv_obj_create(s_list);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, ROW_W, ROW_H);
    lv_obj_set_style_radius(r, 14, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(UI_PANEL), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(r, 2, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(i < 3 ? RANK_COL[i] : UI_PANEL_EDGE), 0);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(r, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    s_row[i] = r;

    s_rank[i] = lv_label_create(r);
    lv_obj_set_style_text_font(s_rank[i], &font_num_m, 0);
    lv_obj_set_style_text_color(s_rank[i], lv_color_hex(i < 3 ? RANK_COL[i] : UI_SUB), 0);
    lv_label_set_text_fmt(s_rank[i], "%d", i + 1);
    lv_obj_align(s_rank[i], LV_ALIGN_LEFT_MID, 12, 0);

    s_main[i] = lv_label_create(r);
    lv_obj_set_style_text_font(s_main[i], &font_txt_b, 0);
    lv_obj_set_style_text_color(s_main[i], lv_color_hex(UI_TEXT), 0);
    lv_obj_align(s_main[i], LV_ALIGN_TOP_LEFT, 52, 7);

    s_sub[i] = lv_label_create(r);
    lv_obj_set_style_text_font(s_sub[i], &font_txt, 0);
    lv_obj_set_style_text_color(s_sub[i], lv_color_hex(UI_SUB), 0);
    lv_obj_align(s_sub[i], LV_ALIGN_BOTTOM_LEFT, 52, -7);

    s_gear[i] = lv_label_create(r);
    lv_obj_set_style_text_font(s_gear[i], &font_txt_b, 0);
    lv_obj_set_style_text_color(s_gear[i], lv_color_hex(UI_BLUE_LIGHT), 0);
    lv_obj_align(s_gear[i], LV_ALIGN_RIGHT_MID, -12, 0);
}

static void top_update(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr || g_pulls.changes == s_seen) {
        return;
    }
    s_seen = g_pulls.changes;
    int n = 0;
    for (int i = 0; i < PULL_TOP; i++) {
        const pull_t *p = &g_pulls.top[i];
        if (!p->pk_ks) {
            lv_obj_add_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        n++;
        lv_obj_remove_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(s_main[i], "%u KS   %u NM", p->pk_ks, p->pk_nm);
        char k[12];
        ui_fmt_fixed(k, sizeof(k), p->knock10 / 10.0f, 1, false);
        lv_label_set_text_fmt(s_sub[i], "%u.%u-%u.%uk  %u-%u KM/H  %s\xC2\xB0", p->rpm0 / 1000, (p->rpm0 % 1000) / 100,
                              p->rpm1 / 1000, (p->rpm1 % 1000) / 100, p->spd0, p->spd1, k);
        lv_label_set_text_fmt(s_gear[i], "G%d", p->gear);
    }
    if (n) {
        lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    }
}

lv_obj_t *ui_toppulls_create(void)
{
    s_scr = ui_screen();
    ui_title(s_scr, IC_TROPHY, "TOP PULLS");

    s_list = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, ROW_W + 10, 290);
    lv_obj_align(s_list, LV_ALIGN_CENTER, 0, 48);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_list, 8, 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_GESTURE_BUBBLE);
    for (int i = 0; i < PULL_TOP; i++) {
        build_row(i);
    }

    s_empty = ui_label(s_scr, &font_txt_b, UI_SUB, "NO PULLS YET\nFULL THROTTLE IN ONE GEAR", 0, 20);
    lv_obj_set_style_text_align(s_empty, LV_TEXT_ALIGN_CENTER, 0);

    lv_timer_create(top_update, UPDATE_MS, NULL);
    return s_scr;
}
