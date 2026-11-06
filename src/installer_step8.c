#include "lvgl.h"
#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern void* g_installer_win;
static lv_obj_t* g_step8_win;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static void back_btn_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(7);
}

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        installer_goto_step(9);
    }
}

void installer_show_step8(void) {
    if (g_step8_win) {
        lv_obj_clear_flag(g_step8_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(8, g_step8_win);
        return;
    }

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step8_win = lv_obj_create(scr);
    installer_register_step_window(8, g_step8_win);
    lv_obj_set_size(g_step8_win, 800, 640);
    lv_obj_center(g_step8_win);
    lv_obj_set_style_bg_color(g_step8_win, lv_color_hex(0x060D1C), 0);
    lv_obj_set_style_bg_grad_color(g_step8_win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(g_step8_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(g_step8_win, 0, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(g_step8_win);
    lv_label_set_text(title, "Partition Manager");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t* sub = lv_label_create(g_step8_win);
    lv_label_set_text(sub, "Create, resize or select partitions on Disk 0: 512 GB NVMe SSD.");
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 100);

    /* Visual Partition Map (Using a bar for simplicity here, custom drawing could be better) */
    lv_obj_t* p_map_cont = lv_obj_create(g_step8_win);
    lv_obj_set_size(p_map_cont, 600, 40);
    lv_obj_align(p_map_cont, LV_ALIGN_TOP_MID, 0, 150);
    lv_obj_set_style_bg_color(p_map_cont, lv_color_hex(0x121624), 0);
    lv_obj_set_style_border_width(p_map_cont, 0, 0);
    lv_obj_set_style_radius(p_map_cont, 8, 0);
    lv_obj_set_style_pad_all(p_map_cont, 0, 0);
    lv_obj_set_layout(p_map_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(p_map_cont, LV_FLEX_FLOW_ROW);

    // Segment 1 (EFI)
    lv_obj_t* s1 = lv_obj_create(p_map_cont);
    lv_obj_set_size(s1, 10, LV_PCT(100));
    lv_obj_set_style_bg_color(s1, lv_color_hex(0x7837C3), 0);
    lv_obj_set_style_radius(s1, 0, 0); lv_obj_set_style_border_width(s1, 0, 0);

    // Segment 2 (System)
    lv_obj_t* s2 = lv_obj_create(p_map_cont);
    lv_obj_set_size(s2, 120, LV_PCT(100));
    lv_obj_set_style_bg_color(s2, lv_color_hex(0x1C62DA), 0);
    lv_obj_set_style_radius(s2, 0, 0); lv_obj_set_style_border_width(s2, 0, 0);

    // Segment 3 (Home)
    lv_obj_t* s3 = lv_obj_create(p_map_cont);
    lv_obj_set_size(s3, 360, LV_PCT(100));
    lv_obj_set_style_bg_color(s3, lv_color_hex(0x2D9B55), 0);
    lv_obj_set_style_radius(s3, 0, 0); lv_obj_set_style_border_width(s3, 0, 0);

    // Segment 4 (Swap)
    lv_obj_t* s4 = lv_obj_create(p_map_cont);
    lv_obj_set_size(s4, 20, LV_PCT(100));
    lv_obj_set_style_bg_color(s4, lv_color_hex(0xDA9126), 0);
    lv_obj_set_style_radius(s4, 0, 0); lv_obj_set_style_border_width(s4, 0, 0);

    // Segment 5 (Recovery)
    lv_obj_t* s5 = lv_obj_create(p_map_cont);
    lv_obj_set_size(s5, 10, LV_PCT(100));
    lv_obj_set_style_bg_color(s5, lv_color_hex(0xB43C3C), 0);
    lv_obj_set_style_radius(s5, 0, 0); lv_obj_set_style_border_width(s5, 0, 0);

    /* Partition Table */
    lv_obj_t* table = lv_table_create(g_step8_win);
    lv_obj_set_size(table, 600, 240);
    lv_obj_align(table, LV_ALIGN_TOP_MID, 0, 210);
    lv_obj_set_style_bg_color(table, lv_color_hex(0x0D1524), 0);
    lv_obj_set_style_border_color(table, lv_color_hex(0x1E2A3E), 0);
    lv_obj_set_style_text_color(table, lv_color_hex(0xEEF4FF), 0);
    
    lv_table_set_col_cnt(table, 5);
    lv_table_set_col_width(table, 0, 150); // Name
    lv_table_set_col_width(table, 1, 100); // FS
    lv_table_set_col_width(table, 2, 100); // Size
    lv_table_set_col_width(table, 3, 100); // Used
    lv_table_set_col_width(table, 4, 150); // Mount
    
    lv_table_set_cell_value(table, 0, 0, "Name");
    lv_table_set_cell_value(table, 0, 1, "File System");
    lv_table_set_cell_value(table, 0, 2, "Size");
    lv_table_set_cell_value(table, 0, 3, "Used");
    lv_table_set_cell_value(table, 0, 4, "Mount Point");

    const char* p_name[] = {"EFI System", "System", "Home", "Swap", "Recovery"};
    const char* p_fs[] = {"FAT32", "ext4", "ext4", "swap", "ext4"};
    const char* p_sz[] = {"512 MB", "100 GB", "300 GB", "8 GB", "4 GB"};
    const char* p_usd[] = {"33 MB", "--", "--", "--", "--"};
    const char* p_mnt[] = {"/boot/efi", "/", "/home", "swap", "/recovery"};

    for (int i=0; i<5; i++) {
        lv_table_set_cell_value(table, i+1, 0, p_name[i]);
        lv_table_set_cell_value(table, i+1, 1, p_fs[i]);
        lv_table_set_cell_value(table, i+1, 2, p_sz[i]);
        lv_table_set_cell_value(table, i+1, 3, p_usd[i]);
        lv_table_set_cell_value(table, i+1, 4, p_mnt[i]);
    }

    /* Action Buttons (Add, Edit, Delete, Resize) */
    lv_obj_t* act_cont = lv_obj_create(g_step8_win);
    lv_obj_set_size(act_cont, 600, 50);
    lv_obj_align(act_cont, LV_ALIGN_TOP_MID, 0, 470);
    lv_obj_set_style_bg_opa(act_cont, 0, 0);
    lv_obj_set_style_border_width(act_cont, 0, 0);
    lv_obj_set_layout(act_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(act_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(act_cont, 15, 0);

    const char* acts[] = {"+ Add", "Edit", "Delete", "Resize"};
    for (int i=0; i<4; i++) {
        lv_obj_t* b = lv_btn_create(act_cont);
        lv_obj_set_size(b, 100, 40);
        if (i==0) lv_obj_set_style_bg_color(b, lv_color_hex(0x1E90FF), 0);
        else lv_obj_set_style_bg_color(b, lv_color_hex(0x1E243C), 0);
        lv_obj_t* lbl = lv_label_create(b);
        lv_label_set_text(lbl, acts[i]);
        lv_obj_center(lbl);
    }

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(g_step8_win);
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
}
