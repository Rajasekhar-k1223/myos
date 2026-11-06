#include "lvgl.h"
#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern void* g_installer_win;
static lv_obj_t* g_step7_win;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static int selected_disk = -1;
static lv_obj_t* disk_cards[3];

static const char* disk_names[] = {"Disk 0", "Disk 1", "Disk 2"};
static const char* disk_models[] = {"Samsung SSD 970 EVO", "Seagate Barracuda", "Generic USB Flash"};
static const char* disk_caps[] = {"512 GB NVMe SSD", "1 TB HDD", "128 GB USB Drive"};
static int disk_pcts[] = {85, 42, 18};

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step7_win) lv_obj_add_flag(g_step7_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 8;
        extern void installer_show_step8(void);
        installer_show_step8();
    }
}

static void disk_item_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        selected_disk = idx;
        installer_state_t* st = installer_get_state();
        if (st->selected_disk != idx) {
            st->selected_disk = idx;
            st->authorization_valid = 0;
            st->install_confirmed = 0;
        }

        for (int i = 0; i < 3; i++) {
            if (!disk_cards[i]) continue;
            if (i == idx) {
                lv_obj_set_style_border_color(disk_cards[i], lv_color_hex(0x1E90FF), 0);
                lv_obj_set_style_border_width(disk_cards[i], 2, 0);
                lv_obj_set_style_bg_color(disk_cards[i], lv_color_hex(0x103A80), 0);
            } else {
                lv_obj_set_style_border_color(disk_cards[i], lv_color_hex(0x1E2A3E), 0);
                lv_obj_set_style_border_width(disk_cards[i], 1, 0);
                lv_obj_set_style_bg_color(disk_cards[i], lv_color_hex(0x0D1524), 0);
            }
        }
    }
}

void installer_show_step7(void) {
    if (g_step7_win) {
        lv_obj_clear_flag(g_step7_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(7, g_step7_win);
        return;
    }

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step7_win = lv_obj_create(scr);
    installer_register_step_window(7, g_step7_win);
    lv_obj_set_size(g_step7_win, 800, 640);
    lv_obj_center(g_step7_win);
    lv_obj_set_style_bg_color(g_step7_win, lv_color_hex(0x060D1C), 0);
    lv_obj_set_style_bg_grad_color(g_step7_win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(g_step7_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(g_step7_win, 0, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(g_step7_win);
    lv_label_set_text(title, "Select Installation Disk");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t* sub = lv_label_create(g_step7_win);
    lv_label_set_text(sub, "Choose the disk where you want to install ElseaOS.\nWARNING: All data on the selected disk will be erased.");
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0xEE9430), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 100);

    /* Disks List Container */
    lv_obj_t* list = lv_obj_create(g_step7_win);
    lv_obj_set_size(list, 600, 320);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 180);
    lv_obj_set_style_bg_opa(list, 0, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_layout(list, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 10, 0);

    for (int i = 0; i < 3; i++) {
        lv_obj_t* card = lv_obj_create(list);
        disk_cards[i] = card;
        lv_obj_set_size(card, LV_PCT(100), 80);
        lv_obj_set_style_bg_color(card, lv_color_hex(0x0D1524), 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0x1E2A3E), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 8, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, disk_item_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* icon = lv_label_create(card);
        lv_label_set_text(icon, LV_SYMBOL_DRIVE);
        lv_obj_set_style_text_color(icon, lv_color_hex(0x44AA88), 0);
        lv_obj_set_style_text_font(icon, &lv_font_inter_700_48, 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_t* name = lv_label_create(card);
        lv_label_set_text(name, disk_names[i]);
        lv_obj_set_style_text_color(name, lv_color_hex(0x5FC3FF), 0);
        lv_obj_set_style_text_font(name, &lv_font_inter_600_16, 0);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 70, 10);

        lv_obj_t* model = lv_label_create(card);
        lv_label_set_text(model, disk_models[i]);
        lv_obj_set_style_text_color(model, lv_color_hex(0x888888), 0);
        lv_obj_set_style_text_font(model, &lv_font_inter_400_16, 0);
        lv_obj_align(model, LV_ALIGN_BOTTOM_LEFT, 70, -10);

        lv_obj_t* cap = lv_label_create(card);
        lv_label_set_text(cap, disk_caps[i]);
        lv_obj_set_style_text_color(cap, lv_color_hex(0xAAAAAA), 0);
        lv_obj_set_style_text_font(cap, &lv_font_inter_500_16, 0);
        lv_obj_align(cap, LV_ALIGN_TOP_RIGHT, -20, 10);

        lv_obj_t* bar = lv_bar_create(card);
        lv_obj_set_size(bar, 150, 8);
        lv_obj_align(bar, LV_ALIGN_BOTTOM_RIGHT, -20, -15);
        lv_bar_set_value(bar, disk_pcts[i], LV_ANIM_OFF);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x1E90FF), LV_PART_INDICATOR);
    }

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(g_step7_win);
    lv_obj_set_size(btn_cont, 800, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    lv_obj_t* adv_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(adv_btn, 160, 40);
    lv_obj_align(adv_btn, LV_ALIGN_LEFT_MID, 40, 0);
    lv_obj_set_style_bg_color(adv_btn, lv_color_hex(0x161C2C), 0);
    lv_obj_set_style_border_width(adv_btn, 1, 0);
    lv_obj_set_style_border_color(adv_btn, lv_color_hex(0x323A5A), 0);
    lv_obj_t* adv_lbl = lv_label_create(adv_btn);
    lv_label_set_text(adv_lbl, "Advanced Options");
    lv_obj_center(adv_lbl);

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

    selected_disk = -1;
}
