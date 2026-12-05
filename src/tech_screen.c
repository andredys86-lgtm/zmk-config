#include <string.h>
#include <lvgl.h>
#include "tech.h"
#include "tech_screen.h"

/* The OLED is inverted in the overlay: LVGL white is a dark pixel, LVGL black is lit. */
#define MN_BG lv_color_white()
#define MN_FG lv_color_black()

#define SCR_W 128
#define SCR_H 64
#define ROW_W 126

/* columns of a normal row */
#define LBL_X 3
#define LBL_W 44
#define NUM_END 84
#define UNIT_X 88
/* columns of a combined result row */
#define G1_NUM_END 52
#define G1_UNIT_X 55
#define G2_LBL_X 80
#define G2_NUM_END_L 124
#define G2_NUM_END 108
#define NUM_W 44

struct tech_ui_line {
    lv_obj_t *bg;
    lv_obj_t *lbl;
    lv_obj_t *num;
    lv_obj_t *unit;
    lv_obj_t *lbl2;
    lv_obj_t *num2;
    lv_obj_t *unit2;
};

static lv_obj_t *t_root;
static lv_obj_t *t_sbar;
static struct tech_ui_line ui[TECH_LINES];
static struct tech_view tview;
static uint32_t last_ver;
static bool force = true;

static void t_hidden(lv_obj_t *o, bool hide) {
    if (hide) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

static lv_obj_t *t_label(lv_obj_t *parent, lv_text_align_t align) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(l, align, LV_PART_MAIN);
    lv_label_set_text(l, "");
    return l;
}

void tech_screen_build(lv_obj_t *screen) {
    t_root = lv_obj_create(screen);
    lv_obj_remove_style_all(t_root);
    lv_obj_set_pos(t_root, 0, 0);
    lv_obj_set_size(t_root, SCR_W, SCR_H);
    lv_obj_clear_flag(t_root, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < TECH_LINES; i++) {
        struct tech_ui_line *u = &ui[i];
        u->bg = lv_obj_create(t_root);
        lv_obj_remove_style_all(u->bg);
        lv_obj_set_style_bg_color(u->bg, MN_FG, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(u->bg, LV_OPA_COVER, LV_PART_MAIN);
        u->lbl = t_label(t_root, LV_TEXT_ALIGN_LEFT);
        u->num = t_label(t_root, LV_TEXT_ALIGN_RIGHT);
        u->unit = t_label(t_root, LV_TEXT_ALIGN_LEFT);
        u->lbl2 = t_label(t_root, LV_TEXT_ALIGN_LEFT);
        u->num2 = t_label(t_root, LV_TEXT_ALIGN_RIGHT);
        u->unit2 = t_label(t_root, LV_TEXT_ALIGN_LEFT);
        t_hidden(u->bg, true);
        t_hidden(u->lbl, true);
        t_hidden(u->num, true);
        t_hidden(u->unit, true);
        t_hidden(u->lbl2, true);
        t_hidden(u->num2, true);
        t_hidden(u->unit2, true);
    }

    t_sbar = lv_obj_create(t_root);
    lv_obj_remove_style_all(t_sbar);
    lv_obj_set_style_bg_color(t_sbar, MN_FG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(t_sbar, LV_OPA_COVER, LV_PART_MAIN);
    t_hidden(t_sbar, true);

    t_hidden(t_root, true);
}

static void put(lv_obj_t *l, const lv_font_t *font, lv_color_t col, int x, int y, int w,
                const char *text) {
    if (text[0] == '\0') {
        t_hidden(l, true);
        return;
    }
    lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, col, LV_PART_MAIN);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_width(l, w);
    lv_label_set_text(l, text);
    t_hidden(l, false);
}

static void apply(const struct tech_view *v) {
    for (int i = 0; i < TECH_LINES; i++) {
        struct tech_ui_line *u = &ui[i];
        if (i >= v->nlines) {
            t_hidden(u->bg, true);
            t_hidden(u->lbl, true);
            t_hidden(u->num, true);
            t_hidden(u->unit, true);
            t_hidden(u->lbl2, true);
            t_hidden(u->num2, true);
            t_hidden(u->unit2, true);
            continue;
        }
        const struct tech_line *L = &v->line[i];
        const lv_font_t *font = (L->font == 14) ? &lv_font_montserrat_14 : &lv_font_montserrat_10;
        lv_color_t col = L->sel ? MN_BG : MN_FG;
        int y = (int)L->y + ((int)L->h - (int)lv_font_get_line_height(font)) / 2;

        if (L->sel) {
            lv_obj_set_pos(u->bg, 0, L->y);
            lv_obj_set_size(u->bg, ROW_W, L->h);
            t_hidden(u->bg, false);
        } else {
            t_hidden(u->bg, true);
        }

        if (L->list) {
            put(u->lbl, font, col, 6, y, ROW_W - 8, L->label);
            t_hidden(u->num, true);
            t_hidden(u->unit, true);
            t_hidden(u->lbl2, true);
            t_hidden(u->num2, true);
            t_hidden(u->unit2, true);
            continue;
        }

        if (L->two) {
            put(u->lbl, font, col, LBL_X, y, 24, L->label);
            put(u->num, font, col, G1_NUM_END - NUM_W, y, NUM_W, L->num);
            put(u->unit, font, col, G1_UNIT_X, y, 24, L->unit);
            /* second group sits at the right edge: value and unit, or one text */
            int e2 = (L->unit2[0] != '\0') ? G2_NUM_END : G2_NUM_END_L;
            put(u->lbl2, font, col, G2_LBL_X, y, 24, L->label2);
            put(u->num2, font, col, e2 - 60, y, 60, L->num2);
            put(u->unit2, font, col, e2 + 3, y, 12, L->unit2);
        } else {
            put(u->lbl, font, col, LBL_X, y, LBL_W, L->label);
            put(u->num, font, col, NUM_END - 56, y, 56, L->num);
            put(u->unit, font, col, UNIT_X, y, 36, L->unit);
            t_hidden(u->lbl2, true);
            t_hidden(u->num2, true);
            t_hidden(u->unit2, true);
        }
    }

    if (v->sb_h > 0) {
        lv_obj_set_pos(t_sbar, SCR_W - 2, v->sb_y);
        lv_obj_set_size(t_sbar, 2, v->sb_h);
        t_hidden(t_sbar, false);
    } else {
        t_hidden(t_sbar, true);
    }
}

void tech_screen_show(bool show) {
    t_hidden(t_root, !show);
    if (show) {
        force = true;
    }
}

void tech_screen_refresh(void) {
    tech_get_view(&tview);
    if (!force && tview.version == last_ver) {
        return;
    }
    force = false;
    last_ver = tview.version;
    apply(&tview);
}
