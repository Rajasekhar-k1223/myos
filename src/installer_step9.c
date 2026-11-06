#include "lvgl.h"
#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern void* g_installer_win;
static lv_obj_t* g_step9_win;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static int install_type = -1;
static lv_obj_t* type_cards[4];

static const char* t_name[] = {"Erase Disk and Install", "Install Alongside Other OS", "Manual Partitioning", "Upgrade ElseaOS"};
static const char* t_desc[] = {"This will delete all data on the disk.", "Keep your files and install ElseaOS alongside.", "You can create or resize partitions manually.", "Upgrade an existing ElseaOS installation."};
static const char* t_warn[] = {"Destructive", "Safe", "Advanced", "Upgrade"};
static uint32_t t_color[] = {0xD75050, 0x2DC355, 0xE6A028, 0x5FC3FF};

static void back_btn_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(8);
}

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (install_type >= 0) {
            installer_state_t* st = installer_get_state();
            if (st->install_type != install_type) {
                st->install_type = install_type;
                st->authorization_valid = 0;
                st->install_confirmed = 0;
            }
        }
        installer_goto_step(10);
    }
}

static void type_item_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        install_type = idx;

        for (int i = 0; i < 4; i++) {
            if (!type_cards[i]) continue;
            if (i == idx) {
                lv_obj_set_style_border_color(type_cards[i], lv_color_hex(0x1E90FF), 0);
                lv_obj_set_style_border_width(type_cards[i], 2, 0);
                lv_obj_set_style_bg_color(type_cards[i], lv_color_hex(0x103A80), 0);
            } else {
                lv_obj_set_style_border_color(type_cards[i], lv_color_hex(0x1E2A3E), 0);
                lv_obj_set_style_border_width(type_cards[i], 1, 0);
                lv_obj_set_style_bg_color(type_cards[i], lv_color_hex(0x0D1524), 0);
            }
        }
    }
}

void installer_show_step9(void) {
    if (g_step9_win) {
        lv_obj_clear_flag(g_step9_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(9, g_step9_win);
        return;
    }

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step9_win = lv_obj_create(scr);
    installer_register_step_window(9, g_step9_win);
    lv_obj_set_size(g_step9_win, 800, 640);
    lv_obj_center(g_step9_win);
    lv_obj_set_style_bg_color(g_step9_win, lv_color_hex(0x060D1C), 0);
    lv_obj_set_style_bg_grad_color(g_step9_win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(g_step9_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(g_step9_win, 0, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(g_step9_win);
    lv_label_set_text(title, "Choose Installation Type");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t* sub = lv_label_create(g_step9_win);
    lv_label_set_text(sub, "Choose the type of installation you prefer.");
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 100);

    /* Main Container for Options */
    lv_obj_t* list = lv_obj_create(g_step9_win);
    lv_obj_set_size(list, 600, 360);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 160);
    lv_obj_set_style_bg_opa(list, 0, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_layout(list, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 10, 0);

    for (int i=0; i<4; i++) {
        lv_obj_t* card = lv_obj_create(list);
        type_cards[i] = card;
        lv_obj_set_size(card, LV_PCT(100), 75);
        lv_obj_set_style_bg_color(card, lv_color_hex(0x0D1524), 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0x1E2A3E), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 8, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, type_item_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* name = lv_label_create(card);
        lv_label_set_text(name, t_name[i]);
        lv_obj_set_style_text_color(name, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_font(name, &lv_font_inter_600_16, 0);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 20, 10);

        lv_obj_t* desc = lv_label_create(card);
        lv_label_set_text(desc, t_desc[i]);
        lv_obj_set_style_text_color(desc, lv_color_hex(0x888888), 0);
        lv_obj_set_style_text_font(desc, &lv_font_inter_400_16, 0);
        lv_obj_align(desc, LV_ALIGN_BOTTOM_LEFT, 20, -10);

        lv_obj_t* warn = lv_label_create(card);
        lv_label_set_text(warn, t_warn[i]);
        lv_obj_set_style_text_color(warn, lv_color_hex(t_color[i]), 0);
        lv_obj_set_style_text_font(warn, &lv_font_inter_600_16, 0);
        lv_obj_align(warn, LV_ALIGN_RIGHT_MID, -20, 0);
    }

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(g_step9_win);
    lv_obj_set_size(btn_cont, 800, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    /* Back button */
    lv_obj_t* back_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(back_btn, 120, 40);
    lv_obj_align(back_btn, LV_ALIGN_LEFT_MID, 40, 0);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x0F1B2E), 0);
    lv_obj_set_style_border_color(back_btn, lv_color_hex(0x223552), 0);
    lv_obj_set_style_border_width(back_btn, 1, 0);
    lv_obj_set_style_radius(back_btn, 20, 0);
    lv_obj_t* back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, LV_SYMBOL_LEFT " Back");
    lv_obj_center(back_lbl);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 140, 40);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -40, 0);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x1E90FF), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0055FF), 0);
    lv_obj_set_style_shadow_width(cont_btn, 20, 0);
    lv_obj_set_style_radius(cont_btn, 20, 0);
    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Continue " LV_SYMBOL_RIGHT);
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);

    install_type = -1;
}
