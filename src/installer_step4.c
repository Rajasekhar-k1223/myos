#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>

extern void* g_installer_win;
static lv_obj_t* g_step4_win;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static const char* eula_text = 
    "END USER LICENSE AGREEMENT (EULA) FOR AETHER OPERATING SYSTEM\n"
    "Version 11.2 (Lumin)\n"
    "Last Updated: October 2023.\n\n"
    "PLEASE READ THIS AGREEMENT CAREFULLY BEFORE INSTALLING OR USING THE SOFTWARE.\n"
    "BY INSTALLING, COPYING, OR USING AETHER OS, YOU AGREE TO BE BOUND BY THE TERMS...\n\n"
    "The software is licensed, not sold. The software is licensed agreement is, and istent in the\n"
    "software and other collection, and right of your software.\n"
    "You may install one copy of the software on a single device. You may install or copy of this\n"
    "software on the anturn of the porsoratecnant.\n"
    "Restrictions include modifying, reverse engineering, distributing copies, including the software\n"
    "to deploy of its craft aomenes.\n\n"
    "Privacy Policy. The software notice condided agreed for invention, non onvernance, data,\n"
    "accessers, and expernatons agreed to your Privacy Policy.\n\n"
    "Data Collection. The agretes in your collection profaits prcess in the data bena, dettected\n"
    "accesstore, nor and inmerseutive, other ws r agreement.\n\n"
    "Warranties and Limitations of Liability. The data provides reffer to makes ny representations.\n"
    "Aether Corp. makes no representations to any rempetive mo represe anitation, representation,\n"
    "and no terms of liability without any other the terms of any property riability.\n\n"
    "Acceptance implies consent to this software and other or provides to ctemit the truthor.\n"
    "Acceptance implies consent in any concroats of riother document.\n\n"
    "Full terms and conditions (Scroll down for complete document).";

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step4_win) lv_obj_add_flag(g_step4_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 5;
        extern void installer_show_step5(void);
        installer_show_step5();
    }
}

static void back_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step4_win) lv_obj_add_flag(g_step4_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 3;
        extern void installer_show_step3(void);
        installer_show_step3();
    }
}

void installer_show_step4(void) {
    if (g_step4_win) {
        lv_obj_clear_flag(g_step4_win, LV_OBJ_FLAG_HIDDEN);
        if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step4_win = lv_obj_create(scr);
    lv_obj_set_size(g_step4_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_step4_win, lv_color_hex(0x1a1c22), 0);
    lv_obj_set_style_bg_grad_color(g_step4_win, lv_color_hex(0x0a0c10), 0);
    lv_obj_set_style_bg_grad_dir(g_step4_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(g_step4_win, 255, 0);
    lv_obj_set_style_border_width(g_step4_win, 0, 0);
    lv_obj_set_style_radius(g_step4_win, 0, 0);

    /* Main Container (floating glass window) */
    lv_obj_t* main_cont = lv_obj_create(g_step4_win);
    lv_obj_set_size(main_cont, 860, 640);
    lv_obj_center(main_cont);
    lv_obj_set_style_bg_color(main_cont, lv_color_hex(0x181818), 0);
    lv_obj_set_style_bg_opa(main_cont, 150, 0); // frosted glass
    lv_obj_set_style_border_width(main_cont, 1, 0);
    lv_obj_set_style_border_color(main_cont, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(main_cont, 16, 0);
    lv_obj_set_style_shadow_color(main_cont, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_width(main_cont, 80, 0);
    lv_obj_set_style_shadow_opa(main_cont, 150, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(main_cont);
    lv_label_set_text(title, "LICENSE AGREEMENT");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    /* Text Area */
    lv_obj_t* ta = lv_textarea_create(main_cont);
    lv_obj_set_size(ta, 780, 420);
    lv_obj_align(ta, LV_ALIGN_TOP_MID, 0, 90);
    lv_textarea_set_text(ta, eula_text);
    lv_obj_set_style_bg_color(ta, lv_color_hex(0x111111), 0);
    lv_obj_set_style_bg_opa(ta, 200, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(0xDDDDDD), 0);
    lv_obj_set_style_text_font(ta, &lv_font_inter_400_16, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(ta, 12, 0);

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(main_cont);
    lv_obj_set_size(btn_cont, 860, 80);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    /* Decline Button */
    lv_obj_t* back_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(back_btn, 300, 48);
    lv_obj_align(back_btn, LV_ALIGN_LEFT_MID, 80, -10);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x181818), 0);
    lv_obj_set_style_border_width(back_btn, 1, 0);
    lv_obj_set_style_border_color(back_btn, lv_color_hex(0x666666), 0);
    lv_obj_set_style_radius(back_btn, 24, 0);
    lv_obj_t* back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, "Decline");
    lv_obj_center(back_lbl);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);

    /* Accept & Continue Button */
    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 300, 48);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -80, -10);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_width(cont_btn, 30, 0);
    lv_obj_set_style_shadow_spread(cont_btn, 3, 0);
    lv_obj_set_style_shadow_opa(cont_btn, 140, 0);
    lv_obj_set_style_radius(cont_btn, 24, 0);
    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Accept & Continue");
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);
}
