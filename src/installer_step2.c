#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>

extern void* g_installer_win;
static lv_obj_t* g_step2_win;
static lv_obj_t* kbd_list_cont;
static lv_obj_t* g_kb;
static lv_obj_t* g_lbl_prev;
static int selected_kbd = 0;
static int hovered_kbd = -1;

#define NUM_KBDS 8
static const char* kbd_names[NUM_KBDS] = {
    "English (US) - Recommended",
    "English (UK)",
    "French (AZERTY)",
    "German (QWERTZ)",
    "Japanese",
    "Spanish",
    "Portuguese",
    "Arabic"
};

static lv_obj_t* kbd_items[NUM_KBDS];
static lv_obj_t* kbd_labels[NUM_KBDS];

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

extern void bmp_load_to_buffer_scaled(const char*, uint32_t*, int, int, int, int, int, int);

static void apply_item_style(int i) {
    if (!kbd_items[i]) return;
    int is_sel = (i == selected_kbd);
    int is_hov = (i == hovered_kbd);

    if (is_sel) {
        lv_obj_set_style_bg_color(kbd_items[i], lv_color_hex(0x0088ff), 0);
        lv_obj_set_style_bg_opa(kbd_items[i], 255, 0);
        lv_obj_set_style_text_color(kbd_labels[i], lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_shadow_color(kbd_items[i], lv_color_hex(0x0088ff), 0);
        lv_obj_set_style_shadow_width(kbd_items[i], 20, 0);
        lv_obj_set_style_shadow_spread(kbd_items[i], 2, 0);
        lv_obj_set_style_shadow_opa(kbd_items[i], 120, 0);
    } else if (is_hov) {
        lv_obj_set_style_bg_color(kbd_items[i], lv_color_hex(0x2A3545), 0);
        lv_obj_set_style_bg_opa(kbd_items[i], 255, 0);
        lv_obj_set_style_text_color(kbd_labels[i], lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_shadow_width(kbd_items[i], 0, 0);
    } else {
        lv_obj_set_style_bg_color(kbd_items[i], lv_color_hex(0x222222), 0);
        lv_obj_set_style_bg_opa(kbd_items[i], 0, 0);
        lv_obj_set_style_text_color(kbd_labels[i], lv_color_hex(0xCCCCCC), 0);
        lv_obj_set_style_shadow_width(kbd_items[i], 0, 0);
    }
}

static void update_list_styles(void) {
    for (int i = 0; i < NUM_KBDS; i++) apply_item_style(i);
}

static void kbd_item_event_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* obj = lv_event_get_target(e);
    int idx = (int)(uintptr_t)lv_event_get_user_data(e);

    if (code == LV_EVENT_CLICKED) {
        selected_kbd = idx;
        update_list_styles();
        if (g_lbl_prev) {
            char buf[128];
            extern int sprintf(char*, const char*, ...);
            sprintf(buf, "%s Layout", kbd_names[idx]);
            lv_label_set_text(g_lbl_prev, buf);
        }
    } else if (code == LV_EVENT_FOCUSED) {
        hovered_kbd = idx;
        apply_item_style(idx);
    } else if (code == LV_EVENT_DEFOCUSED) {
        if (hovered_kbd == idx) hovered_kbd = -1;
        apply_item_style(idx);
    }
}

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step2_win) lv_obj_add_flag(g_step2_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 3;
        extern void installer_show_step3(void);
        installer_show_step3();
    }
}

static void back_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step2_win) lv_obj_add_flag(g_step2_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 1;
        extern void installer_show_step1(void);
        installer_show_step1();
    }
}

void installer_show_step2(void) {
    if (g_step2_win) {
        lv_obj_clear_flag(g_step2_win, LV_OBJ_FLAG_HIDDEN);
        if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step2_win = lv_obj_create(scr);
    lv_obj_set_size(g_step2_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_step2_win, lv_color_hex(0x381e4c), 0); // vibrant purple
    lv_obj_set_style_bg_grad_color(g_step2_win, lv_color_hex(0x12243d), 0);
    lv_obj_set_style_bg_grad_dir(g_step2_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(g_step2_win, 255, 0);
    lv_obj_set_style_border_width(g_step2_win, 0, 0);
    lv_obj_set_style_radius(g_step2_win, 0, 0);

    /* Main Container (floating glass window) */
    lv_obj_t* main_cont = lv_obj_create(g_step2_win);
    lv_obj_set_size(main_cont, 860, 560);
    lv_obj_center(main_cont);
    lv_obj_set_style_bg_color(main_cont, lv_color_hex(0x181818), 0);
    lv_obj_set_style_bg_opa(main_cont, 210, 0); // frosted glass
    lv_obj_set_style_border_width(main_cont, 1, 0);
    lv_obj_set_style_border_color(main_cont, lv_color_hex(0x444444), 0);
    lv_obj_set_style_radius(main_cont, 16, 0);
    lv_obj_set_style_shadow_color(main_cont, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_width(main_cont, 80, 0);
    lv_obj_set_style_shadow_opa(main_cont, 100, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(main_cont);
    lv_label_set_text(title, "Select Keyboard Layout");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    /* Left Pane - List */
    kbd_list_cont = lv_obj_create(main_cont);
    lv_obj_set_size(kbd_list_cont, 280, 420);
    lv_obj_align(kbd_list_cont, LV_ALIGN_LEFT_MID, 10, 30);
    lv_obj_set_style_bg_color(kbd_list_cont, lv_color_hex(0x161616), 0);
    lv_obj_set_style_bg_opa(kbd_list_cont, 0, 0);
    lv_obj_set_style_border_width(kbd_list_cont, 0, 0);
    lv_obj_set_style_border_side(kbd_list_cont, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(kbd_list_cont, 1, 0);
    lv_obj_set_style_border_color(kbd_list_cont, lv_color_hex(0x333333), 0);
    lv_obj_set_style_pad_all(kbd_list_cont, 10, 0);
    lv_obj_set_flex_flow(kbd_list_cont, LV_FLEX_FLOW_COLUMN);

    for (int i = 0; i < NUM_KBDS; i++) {
        kbd_items[i] = lv_obj_create(kbd_list_cont);
        lv_obj_set_size(kbd_items[i], 220, 40);
        lv_obj_set_style_border_width(kbd_items[i], 0, 0);
        lv_obj_set_style_radius(kbd_items[i], 6, 0);
        
        kbd_labels[i] = lv_label_create(kbd_items[i]);
        lv_label_set_text(kbd_labels[i], kbd_names[i]);
        lv_obj_set_style_text_font(kbd_labels[i], &lv_font_inter_500_16, 0);
        lv_obj_align(kbd_labels[i], LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_add_event_cb(kbd_items[i], kbd_item_event_cb, LV_EVENT_ALL, (void*)(uintptr_t)i);
        lv_obj_add_flag(kbd_items[i], LV_OBJ_FLAG_CLICKABLE);
    }
    update_list_styles();

    /* Right Pane - Preview & Test */
    lv_obj_t* right_cont = lv_obj_create(main_cont);
    lv_obj_set_size(right_cont, 550, 420);
    lv_obj_align(right_cont, LV_ALIGN_RIGHT_MID, -10, 30);
    lv_obj_set_style_bg_color(right_cont, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_bg_opa(right_cont, 0, 0);
    lv_obj_set_style_border_width(right_cont, 0, 0);

    g_lbl_prev = lv_label_create(right_cont);
    lv_label_set_text(g_lbl_prev, "US English QWERTY Layout");
    lv_obj_set_style_text_color(g_lbl_prev, lv_color_hex(0xAAAAAA), 0);
    lv_obj_set_style_text_font(g_lbl_prev, &lv_font_inter_500_16, 0);
    lv_obj_align(g_lbl_prev, LV_ALIGN_TOP_MID, 0, 10);

    /* Text Area for testing */
    lv_obj_t* lbl_test = lv_label_create(right_cont);
    lv_label_set_text(lbl_test, "Type below to test your layout:");
    lv_obj_set_style_text_color(lbl_test, lv_color_hex(0x888888), 0);
    lv_obj_align(lbl_test, LV_ALIGN_TOP_LEFT, 20, 40);

    lv_obj_t* ta = lv_textarea_create(right_cont);
    lv_obj_set_size(ta, 480, 50);
    lv_obj_align(ta, LV_ALIGN_TOP_MID, 0, 70);
    lv_textarea_set_placeholder_text(ta, "Hello World! testing.");
    lv_obj_set_style_bg_color(ta, lv_color_hex(0x111111), 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_border_width(ta, 2, 0);
    lv_obj_set_style_radius(ta, 12, 0);
    lv_obj_set_style_shadow_color(ta, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_width(ta, 30, 0);
    lv_obj_set_style_shadow_spread(ta, 2, 0);
    lv_obj_set_style_shadow_opa(ta, 100, 0);

    /* Virtual Keyboard (3D Style) */
    g_kb = lv_keyboard_create(right_cont);
    lv_obj_set_size(g_kb, 520, 260);
    lv_obj_align(g_kb, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_keyboard_set_textarea(g_kb, ta);
    lv_obj_set_style_bg_color(g_kb, lv_color_hex(0x222428), 0);
    lv_obj_set_style_bg_grad_color(g_kb, lv_color_hex(0x181a1d), 0);
    lv_obj_set_style_bg_grad_dir(g_kb, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(g_kb, 1, 0);
    lv_obj_set_style_border_color(g_kb, lv_color_hex(0x444444), 0);
    lv_obj_set_style_radius(g_kb, 16, 0);
    lv_obj_set_style_pad_all(g_kb, 10, 0);
    // Style the buttons to look 3D
    lv_obj_set_style_bg_color(g_kb, lv_color_hex(0x44474d), LV_PART_ITEMS);
    lv_obj_set_style_bg_grad_color(g_kb, lv_color_hex(0x2a2c30), LV_PART_ITEMS);
    lv_obj_set_style_bg_grad_dir(g_kb, LV_GRAD_DIR_VER, LV_PART_ITEMS);
    lv_obj_set_style_border_width(g_kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(g_kb, lv_color_hex(0x55585d), LV_PART_ITEMS);
    lv_obj_set_style_radius(g_kb, 6, LV_PART_ITEMS);
    lv_obj_set_style_shadow_color(g_kb, lv_color_hex(0x000000), LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(g_kb, 4, LV_PART_ITEMS);
    lv_obj_set_style_shadow_ofs_y(g_kb, 2, LV_PART_ITEMS);

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(main_cont);
    lv_obj_set_size(btn_cont, 860, 70);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, 10);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    /* Accessibility Button */
    lv_obj_t* acc_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(acc_btn, 140, 44);
    lv_obj_align(acc_btn, LV_ALIGN_RIGHT_MID, -30, 0);
    lv_obj_set_style_bg_color(acc_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(acc_btn, 22, 0);
    lv_obj_t* acc_lbl = lv_label_create(acc_btn);
    lv_label_set_text(acc_lbl, LV_SYMBOL_AUDIO " Accessibility");
    lv_obj_center(acc_lbl);

    /* Back Button */
    lv_obj_t* back_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(back_btn, 100, 44);
    lv_obj_align(back_btn, LV_ALIGN_RIGHT_MID, -180, 0);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(back_btn, 22, 0);
    lv_obj_t* back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, "Back");
    lv_obj_center(back_lbl);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);

    /* Continue Button */
    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 130, 44);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -290, 0);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_width(cont_btn, 30, 0);
    lv_obj_set_style_shadow_spread(cont_btn, 3, 0);
    lv_obj_set_style_shadow_opa(cont_btn, 140, 0);
    lv_obj_set_style_radius(cont_btn, 22, 0);
    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Continue");
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);
}
