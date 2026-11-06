#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step11_win = NULL;
static lv_obj_t* ta_fullname = NULL;
static lv_obj_t* ta_username = NULL;
static lv_obj_t* ta_password = NULL;
static lv_obj_t* ta_confirmpw = NULL;
static lv_obj_t* g_keyboard = NULL;
static lv_obj_t* err_label = NULL;
static lv_obj_t* avatar_btns[4] = {0};
static int show_password = 0;
static int selected_avatar = 0;

static const uint32_t avatar_colors[4] = {
    0x0088FF, /* Electric Blue */
    0xA259FF, /* Cyber Purple */
    0x10B981, /* Emerald Green */
    0xF59E0B  /* Solar Amber */
};

static const char* avatar_symbols[4] = {
    LV_SYMBOL_IMAGE,
    LV_SYMBOL_HOME,
    LV_SYMBOL_SETTINGS,
    LV_SYMBOL_PLAY
};

static void update_avatar_styles(void) {
    for (int i = 0; i < 4; i++) {
        if (!avatar_btns[i]) continue;
        if (i == selected_avatar) {
            lv_obj_set_style_border_color(avatar_btns[i], lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_border_width(avatar_btns[i], 3, 0);
            lv_obj_set_style_shadow_color(avatar_btns[i], lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_shadow_width(avatar_btns[i], 20, 0);
        } else {
            lv_obj_set_style_border_color(avatar_btns[i], lv_color_hex(0x223552), 0);
            lv_obj_set_style_border_width(avatar_btns[i], 1, 0);
            lv_obj_set_style_shadow_width(avatar_btns[i], 0, 0);
        }
    }
}

static void avatar_click_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    selected_avatar = idx;
    installer_get_state()->avatar_idx = idx;
    update_avatar_styles();
}

static void ta_focus_event_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        lv_obj_t* target_ta = lv_event_get_target(e);
        if (g_keyboard && target_ta) {
            lv_keyboard_set_textarea(g_keyboard, target_ta);
        }
    }
}

static void toggle_pwd_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    show_password = !show_password;
    if (ta_password) lv_textarea_set_password_mode(ta_password, !show_password);
    if (ta_confirmpw) lv_textarea_set_password_mode(ta_confirmpw, !show_password);

    lv_obj_t* btn = lv_event_get_target(e);
    lv_obj_t* lbl = lv_obj_get_child(btn, 0);
    if (lbl) {
        lv_label_set_text(lbl, show_password ? "Hide Key" : "Show Key");
    }
}

static void step11_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(10);
}

static void step11_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();

    const char* fn = ta_fullname ? lv_textarea_get_text(ta_fullname) : "";
    const char* un = ta_username ? lv_textarea_get_text(ta_username) : "";
    const char* pw = ta_password ? lv_textarea_get_text(ta_password) : "";
    const char* cp = ta_confirmpw ? lv_textarea_get_text(ta_confirmpw) : "";

    /* Validation */
    if (strlen(un) == 0) {
        if (err_label) {
            lv_label_set_text(err_label, "Error: Username cannot be blank.");
            lv_obj_set_style_text_color(err_label, lv_color_hex(0xFF453A), 0);
            lv_obj_clear_flag(err_label, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    if (strlen(pw) == 0) {
        if (err_label) {
            lv_label_set_text(err_label, "Error: Password is required for administrative security.");
            lv_obj_set_style_text_color(err_label, lv_color_hex(0xFF453A), 0);
            lv_obj_clear_flag(err_label, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    if (strcmp(pw, cp) != 0) {
        if (err_label) {
            lv_label_set_text(err_label, "Error: Passwords do not match. Please re-enter.");
            lv_obj_set_style_text_color(err_label, lv_color_hex(0xFF453A), 0);
            lv_obj_clear_flag(err_label, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    /* Valid: Save state without logging passwords */
    strncpy(st->full_name, fn, sizeof(st->full_name) - 1);
    strncpy(st->username, un, sizeof(st->username) - 1);
    strncpy(st->password, pw, sizeof(st->password) - 1);
    strncpy(st->confirm_pw, cp, sizeof(st->confirm_pw) - 1);
    st->avatar_idx = selected_avatar;

    if (err_label) lv_obj_add_flag(err_label, LV_OBJ_FLAG_HIDDEN);

    installer_goto_step(12);
}

void installer_show_step11(void) {
    if (g_step11_win) {
        lv_obj_clear_flag(g_step11_win, LV_OBJ_FLAG_HIDDEN);
        /* Sync inputs from state */
        installer_state_t* st = installer_get_state();
        if (ta_fullname && st->full_name[0]) lv_textarea_set_text(ta_fullname, st->full_name);
        if (ta_username && st->username[0]) lv_textarea_set_text(ta_username, st->username);
        if (ta_password && st->password[0]) lv_textarea_set_text(ta_password, st->password);
        if (ta_confirmpw && st->confirm_pw[0]) lv_textarea_set_text(ta_confirmpw, st->confirm_pw);
        selected_avatar = st->avatar_idx;
        update_avatar_styles();
        return;
    }

    g_step11_win = installer_create_base_screen(
        11,
        "Create Your Account",
        "Set up the system administrator credentials and choose an avatar."
    );

    installer_state_t* st = installer_get_state();

    /* Avatar and Show Key container */
    lv_obj_t* top_row = lv_obj_create(g_step11_win);
    lv_obj_set_size(top_row, 720, 52);
    lv_obj_align(top_row, LV_ALIGN_TOP_MID, 0, 132);
    lv_obj_set_style_bg_opa(top_row, 0, 0);
    lv_obj_set_style_border_width(top_row, 0, 0);
    lv_obj_set_style_pad_all(top_row, 0, 0);

    lv_obj_t* av_title = lv_label_create(top_row);
    lv_label_set_text(av_title, "Select Avatar:");
    lv_obj_set_style_text_font(av_title, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(av_title, lv_color_hex(0xA0AABF), 0);
    lv_obj_align(av_title, LV_ALIGN_LEFT_MID, 10, 0);

    for (int i = 0; i < 4; i++) {
        lv_obj_t* av = lv_btn_create(top_row);
        avatar_btns[i] = av;
        lv_obj_set_size(av, 40, 40);
        lv_obj_align(av, LV_ALIGN_LEFT_MID, 130 + i * 50, 0);
        lv_obj_set_style_radius(av, 20, 0);
        lv_obj_set_style_bg_color(av, lv_color_hex(avatar_colors[i]), 0);
        lv_obj_set_style_pad_all(av, 0, 0);
        lv_obj_add_event_cb(av, avatar_click_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* icn = lv_label_create(av);
        lv_label_set_text(icn, avatar_symbols[i]);
        lv_obj_set_style_text_color(icn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(icn);
    }
    update_avatar_styles();

    /* Show/Hide Password button */
    lv_obj_t* pwd_toggle = lv_btn_create(top_row);
    lv_obj_set_size(pwd_toggle, 110, 34);
    lv_obj_align(pwd_toggle, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_set_style_bg_color(pwd_toggle, lv_color_hex(0x141E30), 0);
    lv_obj_set_style_border_color(pwd_toggle, lv_color_hex(0x2A3B54), 0);
    lv_obj_set_style_border_width(pwd_toggle, 1, 0);
    lv_obj_set_style_radius(pwd_toggle, 17, 0);
    lv_obj_add_event_cb(pwd_toggle, toggle_pwd_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* tog_lbl = lv_label_create(pwd_toggle);
    lv_label_set_text(tog_lbl, "Show Key");
    lv_obj_set_style_text_font(tog_lbl, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(tog_lbl, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(tog_lbl);

    /* Form Fields Grid: 2 rows of 2 columns */
    lv_obj_t* form_grid = lv_obj_create(g_step11_win);
    lv_obj_set_size(form_grid, 720, 150);
    lv_obj_align(form_grid, LV_ALIGN_TOP_MID, 0, 186);
    lv_obj_set_style_bg_opa(form_grid, 0, 0);
    lv_obj_set_style_border_width(form_grid, 0, 0);
    lv_obj_set_style_pad_all(form_grid, 0, 0);

    /* Col 1, Row 1: Full Name */
    lv_obj_t* lbl_fn = lv_label_create(form_grid);
    lv_label_set_text(lbl_fn, "Full Name (Optional)");
    lv_obj_set_style_text_font(lbl_fn, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(lbl_fn, lv_color_hex(0x8B9AB5), 0);
    lv_obj_set_pos(lbl_fn, 10, 0);

    ta_fullname = lv_textarea_create(form_grid);
    lv_obj_set_size(ta_fullname, 335, 38);
    lv_obj_set_pos(ta_fullname, 10, 24);
    lv_textarea_set_one_line(ta_fullname, true);
    lv_textarea_set_placeholder_text(ta_fullname, "e.g. Alex Mercer");
    lv_obj_set_style_bg_color(ta_fullname, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(ta_fullname, lv_color_hex(0x1E2D48), 0);
    lv_obj_set_style_border_width(ta_fullname, 1, 0);
    lv_obj_set_style_radius(ta_fullname, 8, 0);
    lv_obj_set_style_text_color(ta_fullname, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(ta_fullname, ta_focus_event_cb, LV_EVENT_ALL, NULL);

    /* Col 2, Row 1: Username */
    lv_obj_t* lbl_un = lv_label_create(form_grid);
    lv_label_set_text(lbl_un, "Username *");
    lv_obj_set_style_text_font(lbl_un, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(lbl_un, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_pos(lbl_un, 375, 0);

    ta_username = lv_textarea_create(form_grid);
    lv_obj_set_size(ta_username, 335, 38);
    lv_obj_set_pos(ta_username, 375, 24);
    lv_textarea_set_one_line(ta_username, true);
    lv_textarea_set_placeholder_text(ta_username, "e.g. alex");
    lv_obj_set_style_bg_color(ta_username, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(ta_username, lv_color_hex(0x1E2D48), 0);
    lv_obj_set_style_border_width(ta_username, 1, 0);
    lv_obj_set_style_radius(ta_username, 8, 0);
    lv_obj_set_style_text_color(ta_username, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(ta_username, ta_focus_event_cb, LV_EVENT_ALL, NULL);

    /* Col 1, Row 2: Password */
    lv_obj_t* lbl_pw = lv_label_create(form_grid);
    lv_label_set_text(lbl_pw, "Password *");
    lv_obj_set_style_text_font(lbl_pw, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(lbl_pw, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_pos(lbl_pw, 10, 74);

    ta_password = lv_textarea_create(form_grid);
    lv_obj_set_size(ta_password, 335, 38);
    lv_obj_set_pos(ta_password, 10, 98);
    lv_textarea_set_one_line(ta_password, true);
    lv_textarea_set_password_mode(ta_password, true);
    lv_textarea_set_placeholder_text(ta_password, "Enter password");
    lv_obj_set_style_bg_color(ta_password, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(ta_password, lv_color_hex(0x1E2D48), 0);
    lv_obj_set_style_border_width(ta_password, 1, 0);
    lv_obj_set_style_radius(ta_password, 8, 0);
    lv_obj_set_style_text_color(ta_password, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(ta_password, ta_focus_event_cb, LV_EVENT_ALL, NULL);

    /* Col 2, Row 2: Confirm Password */
    lv_obj_t* lbl_cp = lv_label_create(form_grid);
    lv_label_set_text(lbl_cp, "Confirm Password *");
    lv_obj_set_style_text_font(lbl_cp, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(lbl_cp, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_pos(lbl_cp, 375, 74);

    ta_confirmpw = lv_textarea_create(form_grid);
    lv_obj_set_size(ta_confirmpw, 335, 38);
    lv_obj_set_pos(ta_confirmpw, 375, 98);
    lv_textarea_set_one_line(ta_confirmpw, true);
    lv_textarea_set_password_mode(ta_confirmpw, true);
    lv_textarea_set_placeholder_text(ta_confirmpw, "Re-enter password");
    lv_obj_set_style_bg_color(ta_confirmpw, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(ta_confirmpw, lv_color_hex(0x1E2D48), 0);
    lv_obj_set_style_border_width(ta_confirmpw, 1, 0);
    lv_obj_set_style_radius(ta_confirmpw, 8, 0);
    lv_obj_set_style_text_color(ta_confirmpw, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(ta_confirmpw, ta_focus_event_cb, LV_EVENT_ALL, NULL);

    /* Error Validation Banner */
    err_label = lv_label_create(g_step11_win);
    lv_label_set_text(err_label, "");
    lv_obj_set_style_text_font(err_label, &lv_font_inter_500_16, 0);
    lv_obj_align(err_label, LV_ALIGN_TOP_MID, 0, 342);
    lv_obj_add_flag(err_label, LV_OBJ_FLAG_HIDDEN);

    /* Interactive Virtual Keyboard */
    g_keyboard = lv_keyboard_create(g_step11_win);
    lv_obj_set_size(g_keyboard, 720, 200);
    lv_obj_align(g_keyboard, LV_ALIGN_TOP_MID, 0, 368);
    lv_keyboard_set_textarea(g_keyboard, ta_username);
    lv_obj_set_style_bg_color(g_keyboard, lv_color_hex(0x121A2A), 0);
    lv_obj_set_style_border_color(g_keyboard, lv_color_hex(0x223552), 0);
    lv_obj_set_style_border_width(g_keyboard, 1, 0);
    lv_obj_set_style_radius(g_keyboard, 10, 0);

    /* Prefill existing values if present */
    if (st->full_name[0]) lv_textarea_set_text(ta_fullname, st->full_name);
    if (st->username[0]) lv_textarea_set_text(ta_username, st->username);
    if (st->password[0]) lv_textarea_set_text(ta_password, st->password);
    if (st->confirm_pw[0]) lv_textarea_set_text(ta_confirmpw, st->confirm_pw);

    /* Navigation Footer */
    installer_create_nav_footer(g_step11_win, 11, step11_back_event_cb, step11_cont_event_cb, NULL);
}
