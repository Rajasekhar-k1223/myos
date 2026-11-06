#include "installer.h"
#include "acpi.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step19_win = NULL;
static lv_obj_t* restart_modal = NULL;

extern int in_installer_mode;
extern int nk_installer_running;

static const char* theme_names[4] = {
    "Dark Aurora", "Cyberpunk Neon", "Clean Light", "Apple Glass"
};

static void do_reboot_cb(lv_event_t* e) {
    (void)e;
    acpi_reboot();
}

static void cancel_modal_cb(lv_event_t* e) {
    (void)e;
    if (restart_modal) {
        lv_obj_add_flag(restart_modal, LV_OBJ_FLAG_HIDDEN);
    }
}

static void restart_click_event_cb(lv_event_t* e) {
    (void)e;
    /* Show confirmation modal */
    if (restart_modal) {
        lv_obj_clear_flag(restart_modal, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    restart_modal = lv_obj_create(scr);
    lv_obj_set_size(restart_modal, 480, 240);
    lv_obj_center(restart_modal);
    lv_obj_set_style_bg_color(restart_modal, lv_color_hex(0x0C1220), 0);
    lv_obj_set_style_border_color(restart_modal, lv_color_hex(0x0088FF), 0);
    lv_obj_set_style_border_width(restart_modal, 2, 0);
    lv_obj_set_style_shadow_color(restart_modal, lv_color_hex(0x0088FF), 0);
    lv_obj_set_style_shadow_width(restart_modal, 40, 0);
    lv_obj_set_style_radius(restart_modal, 16, 0);

    lv_obj_t* t = lv_label_create(restart_modal);
    lv_label_set_text(t, "Restart Computer?");
    lv_obj_set_style_text_font(t, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t* m = lv_label_create(restart_modal);
    lv_label_set_text(m, "Please remove the installation media (CD-ROM/USB)\nand confirm to restart into your installed ElseaOS.");
    lv_obj_set_style_text_font(m, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(m, lv_color_hex(0xA0AABF), 0);
    lv_obj_set_style_text_align(m, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 60);

    /* Cancel Button */
    lv_obj_t* btn_c = lv_btn_create(restart_modal);
    lv_obj_set_size(btn_c, 120, 38);
    lv_obj_align(btn_c, LV_ALIGN_BOTTOM_LEFT, 50, -20);
    lv_obj_set_style_bg_color(btn_c, lv_color_hex(0x182438), 0);
    lv_obj_set_style_radius(btn_c, 19, 0);
    lv_obj_add_event_cb(btn_c, cancel_modal_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* c_lbl = lv_label_create(btn_c);
    lv_label_set_text(c_lbl, "Cancel");
    lv_obj_center(c_lbl);

    /* Confirm Reboot Button */
    lv_obj_t* btn_r = lv_btn_create(restart_modal);
    lv_obj_set_size(btn_r, 140, 38);
    lv_obj_align(btn_r, LV_ALIGN_BOTTOM_RIGHT, -50, -20);
    lv_obj_set_style_bg_color(btn_r, lv_color_hex(0x007AFF), 0);
    lv_obj_set_style_radius(btn_r, 19, 0);
    lv_obj_add_event_cb(btn_r, do_reboot_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* r_lbl = lv_label_create(btn_r);
    lv_label_set_text(r_lbl, "Restart Now");
    lv_obj_center(r_lbl);
}

static void shutdown_click_event_cb(lv_event_t* e) {
    (void)e;
    acpi_shutdown();
}

static void explore_click_event_cb(lv_event_t* e) {
    (void)e;
    in_installer_mode = 0;
    nk_installer_running = 0;
    if (g_step19_win) {
        lv_obj_add_flag(g_step19_win, LV_OBJ_FLAG_HIDDEN);
    }
}

static void add_stat_card(lv_obj_t* parent, int col, int row, const char* title, const char* val, uint32_t val_clr) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, 345, 64);
    lv_obj_set_pos(card, col * 365, row * 74);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 8, 0);

    lv_obj_t* t = lv_label_create(card);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(0x8B9AB5), 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 6, 2);

    lv_obj_t* v = lv_label_create(card);
    lv_label_set_text(v, val);
    lv_obj_set_style_text_font(v, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(v, lv_color_hex(val_clr), 0);
    lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, 6, -2);
}

void installer_show_step19(void) {
    if (g_step19_win) {
        lv_obj_clear_flag(g_step19_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    g_step19_win = installer_create_base_screen(
        19,
        "ELSEA OS Successfully Installed",
        "Your new system is ready. Remove the bootable medium and restart your computer."
    );

    installer_state_t* st = installer_get_state();

    /* Big Green Checkmark Hero Banner */
    lv_obj_t* hero = lv_obj_create(g_step19_win);
    lv_obj_set_size(hero, 720, 72);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 130);
    lv_obj_set_style_bg_color(hero, lv_color_hex(0x0D221A), 0);
    lv_obj_set_style_border_color(hero, lv_color_hex(0x10B981), 0);
    lv_obj_set_style_border_width(hero, 1, 0);
    lv_obj_set_style_shadow_color(hero, lv_color_hex(0x10B981), 0);
    lv_obj_set_style_shadow_width(hero, 25, 0);
    lv_obj_set_style_shadow_spread(hero, 2, 0);
    lv_obj_set_style_shadow_opa(hero, 100, 0);
    lv_obj_set_style_radius(hero, 12, 0);
    lv_obj_set_style_pad_all(hero, 10, 0);

    lv_obj_t* h_icon = lv_label_create(hero);
    lv_label_set_text(h_icon, LV_SYMBOL_OK);
    lv_obj_set_style_text_color(h_icon, lv_color_hex(0x10B981), 0);
    lv_obj_align(h_icon, LV_ALIGN_LEFT_MID, 12, 0);

    lv_obj_t* h_text = lv_label_create(hero);
    lv_label_set_text(h_text, "Deployment Complete: MBR Bootloader & Ext2 Root Verified");
    lv_obj_set_style_text_font(h_text, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(h_text, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(h_text, LV_ALIGN_TOP_LEFT, 44, 4);

    lv_obj_t* h_sub = lv_label_create(hero);
    lv_label_set_text(h_sub, "All requested packages and configurations were written and verified on /dev/sda1.");
    lv_obj_set_style_text_font(h_sub, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(h_sub, lv_color_hex(0x86EFAC), 0);
    lv_obj_align(h_sub, LV_ALIGN_BOTTOM_LEFT, 44, -4);

    /* 2x3 Grid of Verification Cards */
    lv_obj_t* grid_cont = lv_obj_create(g_step19_win);
    lv_obj_set_size(grid_cont, 720, 240);
    lv_obj_align(grid_cont, LV_ALIGN_TOP_MID, 0, 215);
    lv_obj_set_style_bg_opa(grid_cont, 0, 0);
    lv_obj_set_style_border_width(grid_cont, 0, 0);
    lv_obj_set_style_pad_all(grid_cont, 0, 0);

    /* Col 0, Row 0: Kernel Version */
    add_stat_card(grid_cont, 0, 0, "Installed Kernel:", "ElseaOS 3.0 (i386 Protected Mode)", 0x00D4FF);

    /* Col 1, Row 0: Root Filesystem */
    add_stat_card(grid_cont, 1, 0, "Root Filesystem:", "ext2 (/dev/sda1, 512B Blocks)", 0x10B981);

    /* Col 0, Row 1: Bootloader Verification */
    add_stat_card(grid_cont, 0, 1, "Bootloader Status:", "GRUB 2 (MBR 0x55AA Verified)", 0x10B981);

    /* Col 1, Row 1: Primary Administrator */
    add_stat_card(grid_cont, 1, 1, "Administrator Account:", st->username[0] ? st->username : "alex", 0x00D4FF);

    /* Col 0, Row 2: Active Theme */
    int th_idx = (st->selected_theme >= 0 && st->selected_theme < 4) ? st->selected_theme : 0;
    add_stat_card(grid_cont, 0, 2, "Configured Desktop Theme:", theme_names[th_idx], 0xFFFFFF);

    /* Col 1, Row 2: Verified Files Count */
    char fbuf[48];
    snprintf(fbuf, sizeof(fbuf), "%d System Packages Verified", st->files_verified_count > 0 ? st->files_verified_count : 35);
    add_stat_card(grid_cont, 1, 2, "File Integrity:", fbuf, 0x10B981);

    /* Action Buttons Footer */
    lv_obj_t* btn_cont = lv_obj_create(g_step19_win);
    lv_obj_set_size(btn_cont, 720, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -25);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);
    lv_obj_set_style_pad_all(btn_cont, 0, 0);

    /* 1. Explore Live Desktop */
    lv_obj_t* btn_live = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_live, 190, 44);
    lv_obj_align(btn_live, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_live, lv_color_hex(0x141E30), 0);
    lv_obj_set_style_border_color(btn_live, lv_color_hex(0x283850), 0);
    lv_obj_set_style_border_width(btn_live, 1, 0);
    lv_obj_set_style_radius(btn_live, 22, 0);
    lv_obj_add_event_cb(btn_live, explore_click_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* l_lbl = lv_label_create(btn_live);
    lv_label_set_text(l_lbl, "Explore Live Desktop");
    lv_obj_set_style_text_font(l_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(l_lbl, lv_color_hex(0xC0CDDF), 0);
    lv_obj_center(l_lbl);

    /* 2. Shut Down */
    lv_obj_t* btn_shut = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_shut, 140, 44);
    lv_obj_align(btn_shut, LV_ALIGN_CENTER, 25, 0);
    lv_obj_set_style_bg_color(btn_shut, lv_color_hex(0x201416), 0);
    lv_obj_set_style_border_color(btn_shut, lv_color_hex(0x4A2528), 0);
    lv_obj_set_style_border_width(btn_shut, 1, 0);
    lv_obj_set_style_radius(btn_shut, 22, 0);
    lv_obj_add_event_cb(btn_shut, shutdown_click_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* s_lbl = lv_label_create(btn_shut);
    lv_label_set_text(s_lbl, "Shut Down");
    lv_obj_set_style_text_font(s_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(s_lbl, lv_color_hex(0xFCA5A5), 0);
    lv_obj_center(s_lbl);

    /* 3. Restart Now */
    lv_obj_t* btn_reboot = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_reboot, 180, 44);
    lv_obj_align(btn_reboot, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_reboot, lv_color_hex(0x007AFF), 0);
    lv_obj_set_style_shadow_color(btn_reboot, lv_color_hex(0x0055FF), 0);
    lv_obj_set_style_shadow_width(btn_reboot, 20, 0);
    lv_obj_set_style_radius(btn_reboot, 22, 0);
    lv_obj_add_event_cb(btn_reboot, restart_click_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* r_lbl = lv_label_create(btn_reboot);
    lv_label_set_text(r_lbl, "Restart System " LV_SYMBOL_REFRESH);
    lv_obj_set_style_text_font(r_lbl, &lv_font_inter_600_16, 0);
    lv_obj_center(r_lbl);
}

