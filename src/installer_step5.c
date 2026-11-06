#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>

extern void* g_installer_win;
static lv_obj_t* g_step5_win;

static lv_obj_t* hw_rows[6];
static lv_obj_t* hw_icons[6];
static lv_obj_t* hw_stats[6];
static const char* hw_stat_texts[6] = {
    "COMPATIBLE", "32 GB DETECTED", "1.8 TB AVAILABLE", "RTX 4070 FOUND", "ENABLED", "DETECTED"
};
static int hw_scan_tick = 0;
static lv_obj_t* hw_bar;
static lv_obj_t* hw_cont_btn;
static lv_timer_t* hw_timer;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step5_win) lv_obj_add_flag(g_step5_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 6;
        extern void installer_show_step6(void);
        installer_show_step6();
    }
}

static void add_check_item(lv_obj_t* parent, int idx, const char* label_text, int y_ofs) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, 600, 40);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y_ofs);
    lv_obj_set_style_bg_opa(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    
    // Hidden style initially (no glow)
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(0x333333), 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_radius(row, 8, 0);

    lv_obj_t* icon = lv_label_create(row);
    lv_label_set_text(icon, LV_SYMBOL_MINUS);
    lv_obj_set_style_text_color(icon, lv_color_hex(0x666666), 0);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t* lbl = lv_label_create(row);
    lv_label_set_text(lbl, label_text);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x666666), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_inter_400_16, 0);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 40, 0);

    lv_obj_t* stat = lv_label_create(row);
    lv_label_set_text(stat, "Scanning...");
    lv_obj_set_style_text_color(stat, lv_color_hex(0x666666), 0);
    lv_obj_set_style_text_font(stat, &lv_font_inter_500_16, 0);
    lv_obj_align(stat, LV_ALIGN_RIGHT_MID, -20, 0);

    hw_rows[idx] = row;
    hw_icons[idx] = icon;
    hw_stats[idx] = stat;
}

static void hw_timer_cb(lv_timer_t* timer) {
    if (!g_step5_win || lv_obj_has_flag(g_step5_win, LV_OBJ_FLAG_HIDDEN)) return;

    if (hw_scan_tick < 6) {
        int i = hw_scan_tick;
        lv_label_set_text(hw_icons[i], LV_SYMBOL_OK);
        lv_obj_set_style_text_color(hw_icons[i], lv_color_hex(0x44FF77), 0);
        lv_obj_set_style_border_color(hw_rows[i], lv_color_hex(0x22AA44), 0);
        lv_obj_set_style_shadow_color(hw_rows[i], lv_color_hex(0x22ff44), 0);
        lv_obj_set_style_shadow_width(hw_rows[i], 30, 0); // neon glow
        lv_obj_set_style_shadow_spread(hw_rows[i], 3, 0);
        lv_obj_set_style_shadow_opa(hw_rows[i], 120, 0);
        lv_label_set_text(hw_stats[i], hw_stat_texts[i]);
        lv_obj_set_style_text_color(hw_stats[i], lv_color_hex(0x44FF77), 0);
        
        lv_obj_t* lbl = lv_obj_get_child(hw_rows[i], 1);
        if(lbl) lv_obj_set_style_text_color(lbl, lv_color_hex(0xDDDDDD), 0);

        lv_bar_set_value(hw_bar, (i + 1) * 100 / 6, LV_ANIM_ON);
    } else if (hw_scan_tick == 6) {
        lv_obj_clear_flag(hw_cont_btn, LV_OBJ_FLAG_HIDDEN);
    }
    
    if (hw_scan_tick < 10) hw_scan_tick++;
}

void installer_show_step5(void) {
    if (g_step5_win) {
        lv_obj_clear_flag(g_step5_win, LV_OBJ_FLAG_HIDDEN);
        if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step5_win = lv_obj_create(scr);
    lv_obj_set_size(g_step5_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_step5_win, lv_color_hex(0x111912), 0);
    lv_obj_set_style_bg_grad_color(g_step5_win, lv_color_hex(0x050a06), 0);
    lv_obj_set_style_bg_grad_dir(g_step5_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(g_step5_win, 255, 0);
    lv_obj_set_style_border_width(g_step5_win, 0, 0);
    lv_obj_set_style_radius(g_step5_win, 0, 0);

    /* Main Container (floating glass window) */
    lv_obj_t* main_cont = lv_obj_create(g_step5_win);
    lv_obj_set_size(main_cont, 860, 640);
    lv_obj_center(main_cont);
    lv_obj_set_style_bg_color(main_cont, lv_color_hex(0x181818), 0);
    lv_obj_set_style_bg_opa(main_cont, 150, 0); // frosted glass
    lv_obj_set_style_border_width(main_cont, 1, 0);
    lv_obj_set_style_border_color(main_cont, lv_color_hex(0x334433), 0);
    lv_obj_set_style_radius(main_cont, 16, 0);
    lv_obj_set_style_shadow_color(main_cont, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_width(main_cont, 80, 0);
    lv_obj_set_style_shadow_opa(main_cont, 150, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(main_cont);
    lv_label_set_text(title, "Hardware Check Complete");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t* sub = lv_label_create(main_cont);
    lv_label_set_text(sub, "System: ElseaOS Catalyst (v24.1)\nTarget Device: Generic x86 (SN: XG890001)");
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 80);

    /* List */
    lv_obj_t* list = lv_obj_create(main_cont);
    lv_obj_set_size(list, 680, 280);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 140);
    lv_obj_set_style_bg_opa(list, 0, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    
    add_check_item(list, 0, "Processor: Intel Core i7-13700H (14-Core, 2.4 GHz)", 0);
    add_check_item(list, 1, "System RAM: 32 GB LPDDR5 (5200 MHz)", 45);
    add_check_item(list, 2, "Storage: 2 TB NVMe SSD (Samsung 980 Pro)", 90);
    add_check_item(list, 3, "Graphics: NVIDIA GeForce RTX 4070 (8 GB GDDR6)", 135);
    add_check_item(list, 4, "BIOS/UEFI: UEFI Secure Boot v2.8 (Enabled)", 180);
    add_check_item(list, 5, "Network: Intel Wi-Fi 6E AX211 (Enabled)", 225);

    /* Progress Box */
    lv_obj_t* prog_box = lv_obj_create(main_cont);
    lv_obj_set_size(prog_box, 600, 70);
    lv_obj_align(prog_box, LV_ALIGN_BOTTOM_MID, 0, -80);
    lv_obj_set_style_bg_color(prog_box, lv_color_hex(0x22262C), 0);
    lv_obj_set_style_border_width(prog_box, 0, 0);
    lv_obj_set_style_radius(prog_box, 12, 0);

    lv_obj_t* prog_lbl1 = lv_label_create(prog_box);
    lv_label_set_text(prog_lbl1, "All requirements met.");
    lv_obj_set_style_text_color(prog_lbl1, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(prog_lbl1, &lv_font_inter_600_16, 0);
    lv_obj_align(prog_lbl1, LV_ALIGN_TOP_LEFT, 10, 10);

    lv_obj_t* prog_lbl2 = lv_label_create(prog_box);
    lv_label_set_text(prog_lbl2, "Your system is fully compatible with ElseaOS Catalyst.");
    lv_obj_set_style_text_color(prog_lbl2, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(prog_lbl2, &lv_font_inter_400_16, 0);
    lv_obj_align(prog_lbl2, LV_ALIGN_BOTTOM_LEFT, 10, -10);

    hw_bar = lv_bar_create(prog_box);
    lv_obj_set_size(hw_bar, 150, 10);
    lv_obj_align(hw_bar, LV_ALIGN_RIGHT_MID, -20, 0);
    lv_bar_set_value(hw_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(hw_bar, lv_color_hex(0x44FF77), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_color(hw_bar, lv_color_hex(0x44FF77), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_width(hw_bar, 20, LV_PART_INDICATOR);
    lv_obj_set_style_shadow_spread(hw_bar, 2, LV_PART_INDICATOR);
    lv_obj_set_style_shadow_opa(hw_bar, 150, LV_PART_INDICATOR);

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(main_cont);
    lv_obj_set_size(btn_cont, 860, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    /* Continue Button (Green) */
    hw_cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(hw_cont_btn, 160, 44);
    lv_obj_add_flag(hw_cont_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(hw_cont_btn, LV_ALIGN_CENTER, -90, 0);
    lv_obj_set_style_bg_color(hw_cont_btn, lv_color_hex(0x11cc44), 0);
    lv_obj_set_style_shadow_color(hw_cont_btn, lv_color_hex(0x11cc44), 0);
    lv_obj_set_style_shadow_width(hw_cont_btn, 40, 0);
    lv_obj_set_style_shadow_spread(hw_cont_btn, 5, 0);
    lv_obj_set_style_shadow_opa(hw_cont_btn, 150, 0);
    lv_obj_set_style_radius(hw_cont_btn, 22, 0);
    lv_obj_t* cont_lbl = lv_label_create(hw_cont_btn);
    lv_label_set_text(cont_lbl, "Continue");
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(hw_cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(hw_cont_btn, LV_OBJ_FLAG_CLICKABLE);

    if (!hw_timer) {
        hw_timer = lv_timer_create(hw_timer_cb, 500, NULL);
    }
    hw_scan_tick = 0;
    lv_bar_set_value(hw_bar, 0, LV_ANIM_OFF);

    /* View Report Button */
    lv_obj_t* rep_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(rep_btn, 180, 40);
    lv_obj_align(rep_btn, LV_ALIGN_CENTER, 90, 0);
    lv_obj_set_style_bg_color(rep_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(rep_btn, 20, 0);
    lv_obj_t* rep_lbl = lv_label_create(rep_btn);
    lv_label_set_text(rep_lbl, "View Detailed Report");
    lv_obj_center(rep_lbl);
}
