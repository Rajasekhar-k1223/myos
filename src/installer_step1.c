#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>
#include "installer.h"
#include "langs.h"
#include "tar.h"
#include "kheap.h"
#include "src/extra/libs/tiny_ttf/lv_tiny_ttf.h"

extern void* g_installer_win;
static lv_obj_t* g_step1_win;
static lv_obj_t* lang_list_cont;
static lv_obj_t* lang_items[NUM_LANGS];
static lv_obj_t* lang_radios[NUM_LANGS];
static lv_obj_t* lang_checks[NUM_LANGS];
static lv_obj_t* search_ta;
static int selected_lang = 0;
static lv_obj_t* lang_labels1[NUM_LANGS];
static lv_obj_t* lang_labels2[NUM_LANGS];
static int hovered_lang = -1;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

extern void bmp_load_to_buffer_scaled(const char*, uint32_t*, int, int, int, int, int, int);
extern int sprintf(char*, const char*, ...);

/* ── layout constants ───────────────────────────────────── */
#define CONT_W    580
#define CONT_H    360
#define ITEM_W    262
#define ITEM_H     62
#define GAP_X       8
#define GAP_Y       8
#define PAD        10

static int contains_ignore_case(const char* str, const char* sub) {
    if (!*sub) return 1;
    for (int i = 0; str[i]; i++) {
        int m = 1;
        for (int j = 0; sub[j]; j++) {
            if (!str[i+j]) return 0;
            char a = str[i+j], b = sub[j];
            if (a>='A'&&a<='Z') a+=32;
            if (b>='A'&&b<='Z') b+=32;
            if (a!=b){m=0;break;}
        }
        if (m) return 1;
    }
    return 0;
}

static void apply_item_style(int i) {
    if (!lang_items[i]) return;
    int is_sel = (i == selected_lang);
    int is_hov = (i == hovered_lang);

    if (is_sel) {
        lv_obj_set_style_bg_color(lang_items[i],  lv_color_hex(0x1a2b4c), 0);
        lv_obj_set_style_bg_opa(lang_items[i],   180, 0); // glassmorphism
        lv_obj_set_style_border_color(lang_items[i], lv_color_hex(0x0088ff), 0);
        lv_obj_set_style_border_width(lang_items[i], 2, 0);
        lv_obj_set_style_shadow_color(lang_items[i], lv_color_hex(0x0088ff), 0);
        lv_obj_set_style_shadow_width(lang_items[i], 40, 0); // neon glow spread
        lv_obj_set_style_shadow_spread(lang_items[i], 5, 0);
        lv_obj_set_style_shadow_opa(lang_items[i], 150, 0);
        lv_obj_set_style_border_color(lang_radios[i], lv_color_hex(0x1E90FF), 0);
        lv_obj_set_style_border_width(lang_radios[i], 5, 0);
        lv_obj_set_style_bg_color(lang_radios[i], lv_color_hex(0x000000), 0);
        lv_obj_clear_flag(lang_checks[i], LV_OBJ_FLAG_HIDDEN);
    } else if (is_hov) {
        lv_obj_set_style_bg_color(lang_items[i],  lv_color_hex(0x162030), 0);
        lv_obj_set_style_bg_opa(lang_items[i],   255, 0);
        lv_obj_set_style_border_color(lang_items[i], lv_color_hex(0x3366AA), 0);
        lv_obj_set_style_border_width(lang_items[i], 1, 0);
        lv_obj_set_style_shadow_width(lang_items[i], 0, 0);
        lv_obj_set_style_border_color(lang_radios[i], lv_color_hex(0x888888), 0);
        lv_obj_set_style_border_width(lang_radios[i], 2, 0);
        lv_obj_set_style_bg_color(lang_radios[i], lv_color_hex(0x000000), 0);
        lv_obj_add_flag(lang_checks[i], LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_set_style_bg_color(lang_items[i],  lv_color_hex(0x0D1524), 0);
        lv_obj_set_style_bg_opa(lang_items[i],   230, 0);
        lv_obj_set_style_border_color(lang_items[i], lv_color_hex(0x1E2A3E), 0);
        lv_obj_set_style_border_width(lang_items[i], 1, 0);
        lv_obj_set_style_shadow_width(lang_items[i], 0, 0);
        lv_obj_set_style_border_color(lang_radios[i], lv_color_hex(0x444E62), 0);
        lv_obj_set_style_border_width(lang_radios[i], 2, 0);
        lv_obj_set_style_bg_color(lang_radios[i], lv_color_hex(0x000000), 0);
        lv_obj_add_flag(lang_checks[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(lang_items[i]);
}

static void update_radio_styles(void) {
    for (int i = 0; i < NUM_LANGS; i++)
        apply_item_style(i);
}

/* ── flex layout automatically handles repositioning when items are hidden ────────── */
static void reposition_items(void) {
    // No-op. Handled by LV_FLEX_FLOW_ROW_WRAP.
}

static void lang_item_event_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* target = lv_event_get_target(e);
    int idx = -1;
    for (int i = 0; i < NUM_LANGS; i++)
        if (lang_items[i] == target) { idx = i; break; }
    if (idx < 0) return;

    if (code == LV_EVENT_CLICKED) {
        selected_lang = idx;
        update_radio_styles();
    } else if (code == LV_EVENT_KEY) {
        uint32_t key = lv_indev_get_key(lv_indev_get_act());
        if (key == LV_KEY_ENTER) {
            selected_lang = idx;
            update_radio_styles();
        }
    } else if (code == LV_EVENT_FOCUSED) {
        hovered_lang = idx;
        apply_item_style(idx);
    } else if (code == LV_EVENT_DEFOCUSED) {
        if (hovered_lang == idx) hovered_lang = -1;
        apply_item_style(idx);
    }
}

static void search_event_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_VALUE_CHANGED) {
        const char* txt = lv_textarea_get_text(search_ta);
        for (int i = 0; i < NUM_LANGS; i++) {
            if (contains_ignore_case(LANGS[i].primary, txt) ||
                contains_ignore_case(LANGS[i].secondary, txt))
                lv_obj_clear_flag(lang_items[i], LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(lang_items[i], LV_OBJ_FLAG_HIDDEN);
        }
        reposition_items();
    } else if (code == LV_EVENT_KEY) {
        uint32_t key = lv_indev_get_key(lv_indev_get_act());
        if (key == LV_KEY_DOWN || key == LV_KEY_ENTER) {
            lv_group_t* g = lv_obj_get_group(search_ta);
            if (g) lv_group_focus_next(g);
        }
    }
}

static void continue_btn_event_cb(lv_event_t* e) {
    int code = lv_event_get_code(e);
    if(code == LV_EVENT_CLICKED) {
        // Hide Step 1 LVGL window
        if (g_step1_win) {
            lv_obj_add_flag(g_step1_win, LV_OBJ_FLAG_HIDDEN);
        }
        // Also hide the Welcome screen LVGL window underneath
        if (g_installer_win) {
            lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        }
        
        // Progress to next step (Keyboard Layout)
        extern int current_step;
        current_step = 2; 
        extern void installer_show_step2(void);
        installer_show_step2();
    }
}

static void back_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_obj_del(g_step1_win);
        g_step1_win = NULL;
        lv_obj_clear_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground((lv_obj_t*)g_installer_win);
        lv_obj_invalidate((lv_obj_t*)g_installer_win);
        extern int current_step;
        current_step = 0;
    }
}

/* ── per-flag pixel buffers (static, loaded once) ────────── */
static uint32_t  s_flag_buf[NUM_LANGS][36 * 24];
static lv_img_dsc_t s_flag_dsc[NUM_LANGS];
static bool s_flag_loaded[NUM_LANGS];

static void load_flag_once(int i) {
    if (s_flag_loaded[i]) return;
    char name[24];
    sprintf(name, "flag_%d.bmp", i);
    size_t sz;
    if (!tar_get_file(name, &sz)) return;
    /* scale flag BMP to 36×24 to keep 3:2 aspect ratio */
    bmp_load_to_buffer_scaled(name, s_flag_buf[i], 36, 24, 0, 0, 36, 24);
    /* set all pixels fully opaque */
    for (int p = 0; p < 36 * 24; p++)
        s_flag_buf[i][p] |= 0xFF000000;
    s_flag_dsc[i].header.always_zero = 0;
    s_flag_dsc[i].header.w  = 36;
    s_flag_dsc[i].header.h  = 24;
    s_flag_dsc[i].data_size = 36 * 24 * 4;
    s_flag_dsc[i].header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    s_flag_dsc[i].data      = (const uint8_t*)s_flag_buf[i];
    s_flag_loaded[i] = true;
}

/* ─────────────────────────────────────────────────────────── */
void installer_show_step1(void) {
    if (g_step1_win) {
        lv_obj_clear_flag(g_step1_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    /* ── TTF fallback fonts (once only) ─────────────────── */
    static bool fonts_linked = false;
    if (!fonts_linked) {
        size_t tsz = 0;
        void* tdata = tar_get_file("font.ttf", &tsz);
        if (tdata && tsz > 0) {
            lv_font_t* f16 = lv_tiny_ttf_create_data(tdata, tsz, 16);
            lv_font_t* f48 = lv_tiny_ttf_create_data(tdata, tsz, 48);
            if (f16) {
                ((lv_font_t*)&lv_font_inter_600_16)->fallback = f16;
                ((lv_font_t*)&lv_font_inter_500_16)->fallback = f16;
                ((lv_font_t*)&lv_font_inter_400_16)->fallback = f16;
            }
            if (f48) ((lv_font_t*)&lv_font_inter_700_48)->fallback = f48;
        }
        fonts_linked = true;
    }

    /* pre-load all flag BMPs */
    for (int i = 0; i < NUM_LANGS; i++) load_flag_once(i);

    /* ── root window ─────────────────────────────────────── */
    g_step1_win = lv_obj_create(lv_scr_act());
    lv_obj_set_size(g_step1_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_step1_win,      lv_color_hex(0x081524), 0); // dark cyan/blue
    lv_obj_set_style_bg_grad_color(g_step1_win, lv_color_hex(0x03060c), 0);
    lv_obj_set_style_bg_grad_dir(g_step1_win,   LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(g_step1_win,        255, 0);
    lv_obj_set_style_border_width(g_step1_win,  0, 0);
    lv_obj_set_style_radius(g_step1_win,        0, 0);
    lv_obj_clear_flag(g_step1_win, LV_OBJ_FLAG_SCROLLABLE);

    /* ── "OS INSTALLER" header ───────────────────────────── */
    lv_obj_t* header = lv_label_create(g_step1_win);
    lv_label_set_text(header, "OS INSTALLER");
    lv_obj_set_style_text_color(header, lv_color_hex(0x6688AA), 0);
    lv_obj_set_style_text_font(header,  &lv_font_inter_600_16, 0);
    lv_obj_align(header, LV_ALIGN_TOP_LEFT, 20, 20);

    /* ── big title ───────────────────────────────────────── */
    lv_obj_t* title = lv_label_create(g_step1_win);
    lv_label_set_text(title, "Select Your Language");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title,  &lv_font_inter_700_48, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 28);

    /* ── globe (luminance-based alpha) ───────────────────── */
    static uint32_t globe_buf[300 * 300];
    static lv_img_dsc_t globe_dsc;
    bmp_load_to_buffer_scaled("globe.bmp", globe_buf, 300, 300, 0, 0, 300, 300);
    for (int p = 0; p < 300 * 300; p++) {
        uint32_t px = globe_buf[p];
        uint32_t r = (px >> 16) & 0xFF, g2 = (px >> 8) & 0xFF, b = px & 0xFF;
        uint32_t lum = (r*77 + g2*150 + b*29) >> 8;
        globe_buf[p] = ((lum < 15 ? 0u : 255u) << 24) | (r << 16) | (g2 << 8) | b;
    }
    globe_dsc.header.always_zero = 0;
    globe_dsc.header.w  = 300;
    globe_dsc.header.h  = 300;
    globe_dsc.data_size = 300 * 300 * 4;
    globe_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    globe_dsc.data      = (const uint8_t*)globe_buf;
    lv_obj_t* globe_img = lv_img_create(g_step1_win);
    lv_img_set_src(globe_img, &globe_dsc);
    lv_obj_align(globe_img, LV_ALIGN_TOP_MID, 0, 80);

    /* ── search bar ──────────────────────────────────────── */
    search_ta = lv_textarea_create(g_step1_win);
    lv_obj_add_flag(search_ta, LV_OBJ_FLAG_HIDDEN); // Hidden to match mockup
    lv_obj_set_size(search_ta, 380, 38);
    lv_obj_align(search_ta, LV_ALIGN_TOP_MID, 0, 230);
    lv_textarea_set_one_line(search_ta, true);
    lv_textarea_set_placeholder_text(search_ta, "Search languages...");
    lv_obj_add_event_cb(search_ta, search_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(search_ta, search_event_cb, LV_EVENT_KEY, NULL);
    lv_obj_set_style_bg_color(search_ta,     lv_color_hex(0x0D1524), 0);
    lv_obj_set_style_text_color(search_ta,   lv_color_hex(0xCCDDFF), 0);
    lv_obj_set_style_border_color(search_ta, lv_color_hex(0x2244AA), 0);
    lv_obj_set_style_border_width(search_ta, 1, 0);
    lv_obj_set_style_radius(search_ta, 20, 0);
    lv_obj_set_style_pad_hor(search_ta, 16, 0);

    /* ── language grid container ─────────────────────────── */
    lang_list_cont = lv_obj_create(g_step1_win);
    lv_obj_set_size(lang_list_cont, CONT_W, CONT_H);
    lv_obj_align(lang_list_cont, LV_ALIGN_TOP_MID, 0, 380); // Move down under globe
    /* Use Flex Layout for automatic grid positioning and scrolling */
    lv_obj_set_layout(lang_list_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(lang_list_cont, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(lang_list_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(lang_list_cont, GAP_Y, 0);
    lv_obj_set_style_pad_column(lang_list_cont, GAP_X, 0);
    lv_obj_set_style_pad_all(lang_list_cont, PAD, 0);

    lv_obj_set_style_bg_color(lang_list_cont,    lv_color_hex(0x111b2b), 0);
    lv_obj_set_style_bg_opa(lang_list_cont,     160, 0); // glassmorphism
    lv_obj_set_style_border_color(lang_list_cont, lv_color_hex(0x3a4b6c), 0);
    lv_obj_set_style_border_width(lang_list_cont, 1, 0);
    lv_obj_set_style_radius(lang_list_cont,      14, 0);
    /* scrolling */
    lv_obj_add_flag(lang_list_cont,   LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(lang_list_cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(lang_list_cont, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(lang_list_cont, lv_color_hex(0x1E90FF), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(lang_list_cont,   255,                    LV_PART_SCROLLBAR);
    lv_obj_set_style_width(lang_list_cont,      5,                    LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(lang_list_cont,     3,                    LV_PART_SCROLLBAR);
    /* clip children to container bounds */
    lv_obj_add_flag(lang_list_cont, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    /* ── keyboard/mouse input group ──────────────────────── */
    extern lv_indev_t* indev_keypad;
    lv_group_t* key_group = lv_group_create();
    lv_group_add_obj(key_group, search_ta);
    if (indev_keypad) lv_indev_set_group(indev_keypad, key_group);

    /* ── build 120 language items ────────────────────────── */
    for (int i = 0; i < NUM_LANGS; i++) {
        lv_obj_t* item = lv_obj_create(lang_list_cont);
        lang_items[i] = item;
        lv_obj_set_size(item, ITEM_W, ITEM_H);
        // Position is handled by flex layout automatically
        lv_obj_set_style_radius(item, 10, 0);
        lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(item,  LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_set_style_pad_all(item, 0, 0);

        /* ── radio dot ───────────────────────────────────── */
        lv_obj_t* radio = lv_obj_create(item);
        lang_radios[i] = radio;
        lv_obj_set_size(radio, 16, 16);
        lv_obj_align(radio, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_set_style_radius(radio, 8, 0);
        lv_obj_clear_flag(radio, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        /* ── flag: circular container + image ────────────── */
        /* container clips to a circle */
        lv_obj_t* flag_cont = lv_obj_create(item);
        lv_obj_set_size(flag_cont, 36, 36);
        lv_obj_align(flag_cont, LV_ALIGN_LEFT_MID, 32, 0);
        lv_obj_set_style_radius(flag_cont,   18, 0);       /* circle */
        lv_obj_set_style_clip_corner(flag_cont, true, 0);
        lv_obj_set_style_border_width(flag_cont, 0, 0);
        lv_obj_set_style_pad_all(flag_cont, 0, 0);
        lv_obj_set_style_bg_color(flag_cont, lv_color_hex(0x1A2234), 0);
        lv_obj_set_style_bg_opa(flag_cont, 255, 0);
        lv_obj_clear_flag(flag_cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        if (s_flag_loaded[i]) {
            /* flag is 36×24 — center vertically (36-24)/2 = 6px offset */
            lv_obj_t* flag_img = lv_img_create(flag_cont);
            lv_img_set_src(flag_img, &s_flag_dsc[i]);
            lv_obj_set_pos(flag_img, 0, 6);  /* center 24px flag in 36px circle */
        }

        /* ── text labels ─────────────────────────────────── */
        lv_obj_t* lbl1 = lv_label_create(item);
        lang_labels1[i] = lbl1;
        lv_label_set_text(lbl1, LANGS[i].primary);
        lv_obj_set_style_text_color(lbl1, lv_color_hex(0xEEF4FF), 0);
        lv_obj_set_style_text_font(lbl1,  &lv_font_inter_500_16, 0);
        lv_obj_set_pos(lbl1, 76, 10);

        lv_obj_t* lbl2 = lv_label_create(item);
        lang_labels2[i] = lbl2;
        lv_label_set_text(lbl2, LANGS[i].secondary);
        lv_obj_set_style_text_color(lbl2, lv_color_hex(0x6688AA), 0);
        lv_obj_set_style_text_font(lbl2,  &lv_font_inter_400_16, 0);
        lv_obj_set_pos(lbl2, 76, 34);

        /* ── checkmark ───────────────────────────────────── */
        lv_obj_t* check = lv_label_create(item);
        lv_label_set_text(check, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(check, lv_color_hex(0x1E90FF), 0);
        lv_obj_align(check, LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_add_flag(check, LV_OBJ_FLAG_HIDDEN);
        lang_checks[i] = check;

        /* ── events ──────────────────────────────────────── */
        lv_obj_add_event_cb(item, lang_item_event_cb, LV_EVENT_CLICKED,   NULL);
        lv_obj_add_event_cb(item, lang_item_event_cb, LV_EVENT_KEY,       NULL);
        lv_obj_add_event_cb(item, lang_item_event_cb, LV_EVENT_FOCUSED,   NULL);
        lv_obj_add_event_cb(item, lang_item_event_cb, LV_EVENT_DEFOCUSED, NULL);
        lv_group_add_obj(key_group, item);
    }

    update_radio_styles();

    /* ── Back button ─────────────────────────────────────── */
    lv_obj_t* back_btn = lv_btn_create(g_step1_win);
    lv_obj_set_size(back_btn, 120, 44);
    lv_obj_align(back_btn, LV_ALIGN_BOTTOM_LEFT, 40, -30);
    lv_obj_set_style_radius(back_btn,      24, 0);
    lv_obj_set_style_bg_opa(back_btn,       0, 0);
    lv_obj_set_style_border_width(back_btn, 2, 0);
    lv_obj_set_style_border_color(back_btn, lv_color_hex(0x3A4860), 0);
    lv_obj_t* back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, "<- Back");
    lv_obj_set_style_text_color(back_lbl, lv_color_hex(0xBBCCDD), 0);
    lv_obj_set_style_text_font(back_lbl,  &lv_font_inter_600_16, 0);
    lv_obj_align(back_lbl, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);

    /* ── Continue button ─────────────────────────────────── */
    lv_obj_t* next_btn = lv_btn_create(g_step1_win);
    lv_obj_set_size(next_btn, 150, 44);
    lv_obj_align(next_btn, LV_ALIGN_BOTTOM_RIGHT, -40, -30);
    lv_obj_set_style_radius(next_btn,        24, 0);
    lv_obj_set_style_bg_color(next_btn,      lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_bg_grad_color(next_btn, lv_color_hex(0x0050CC), 0);
    lv_obj_set_style_shadow_color(next_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_width(next_btn, 40, 0);
    lv_obj_set_style_shadow_spread(next_btn, 5, 0);
    lv_obj_set_style_shadow_opa(next_btn, 120, 0);
    lv_obj_t* next_lbl = lv_label_create(next_btn);
    lv_label_set_text(next_lbl, "Continue");
    lv_obj_set_style_text_color(next_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(next_lbl,  &lv_font_inter_600_16, 0);
    lv_obj_align(next_lbl, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(next_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);
}
