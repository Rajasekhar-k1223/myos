#include "installer.h"
#include "installer_engine.h"
#include <stddef.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

extern void* g_installer_win;
extern int current_step;

static installer_state_t g_state;
static lv_obj_t* step_win_table[INSTALLER_TOTAL_STEPS] = {0};
static lv_obj_t* g_unimplemented_modal = NULL;

static const char* STEP_NAMES[INSTALLER_TOTAL_STEPS] = {
    "Welcome", "Language", "Keyboard", "Time Zone",
    "License", "Hardware Check", "Network", "Disk Selection",
    "Partitions", "Install Type", "Applications", "User Account",
    "Security", "Theme", "Accessibility", "AI Setup",
    "Privacy", "Summary", "Installing", "First Boot"
};

void installer_show_step0(void) {
    if (g_installer_win) {
        lv_obj_clear_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
    }
}

static void (*step_show_table[INSTALLER_TOTAL_STEPS])(void) = {
    installer_show_step0,
    installer_show_step1,
    installer_show_step2,
    installer_show_step3,
    installer_show_step4,
    installer_show_step5,
    installer_show_step6,
    installer_show_step7,
    installer_show_step8,
    installer_show_step9,
    installer_show_step10,
    installer_show_step11,
    installer_show_step12,
    installer_show_step13,
    installer_show_step14,
    installer_show_step15,
    installer_show_step16,
    installer_show_step17,
    installer_show_step18,
    installer_show_step19
};

installer_state_t* installer_get_state(void) {
    if (!g_state.is_initialized) {
        installer_nav_init();
    }
    return &g_state;
}

void installer_nav_init(void) {
    if (g_state.is_initialized) return;

    g_state.selected_lang = 0;
    g_state.selected_kbd = 0;
    g_state.selected_tz = 18;
    g_state.license_accepted = 1;
    g_state.selected_disk = 0;
    g_state.partition_mode = 0;
    g_state.install_type = 0;

    /* Step 10 defaults */
    g_state.app_browser = 1;
    g_state.app_devtools = 1;
    g_state.app_office = 1;
    g_state.app_media = 1;
    g_state.app_games = 0;
    g_state.app_utilities = 1;

    /* Step 11 defaults */
    g_state.full_name[0] = '\0';
    g_state.username[0] = '\0';
    g_state.password[0] = '\0';
    g_state.confirm_pw[0] = '\0';
    g_state.avatar_idx = 0;

    /* Step 12 defaults */
    g_state.enable_fde = 0;
    g_state.enable_tpm = 0;
    g_state.enable_firewall = 1;
    g_state.enable_updates = 1;
    g_state.secure_boot = 0;

    /* Step 13 defaults */
    g_state.selected_theme = 0; /* Dark Aurora */
    g_state.accent_color = 0;

    /* Step 14 defaults */
    g_state.acc_high_contrast = 0;
    g_state.acc_large_text = 0;
    g_state.acc_screen_reader = 0;
    g_state.acc_reduce_motion = 0;

    /* Step 15 defaults */
    g_state.ai_enabled = 1;
    g_state.ai_runtime_type = 0;
    g_state.ai_model_selection = 0;
    g_state.ai_autostart = 1;
    g_state.ai_configure_later = 0;

    /* Step 16 defaults */
    g_state.priv_telemetry = 0;
    g_state.priv_diagnostics = 0;
    g_state.priv_error_reporting = 0;
    g_state.priv_network_privacy = 1;
    g_state.priv_local_only = 1;
    g_state.priv_update_checks = 0;

    /* Storage device defaults */
    g_state.selected_device_id = 0;
    g_state.selected_device_model[0] = '\0';
    g_state.selected_device_serial[0] = '\0';
    g_state.selected_device_capacity_sectors = 0;
    g_state.selected_device_sector_size = 512;

    /* Partition defaults */
    g_state.selected_partition_idx = 0;
    g_state.selected_partition_start_lba = 2048;
    g_state.selected_partition_size_sectors = 65536;
    g_state.selected_partition_type = 0x83;

    /* Step 17 defaults */
    g_state.install_confirmed = 0;
    g_state.authorization_valid = 0;
    g_state.authorized_device_id = 0;
    g_state.authorized_device_model[0] = '\0';
    g_state.authorized_device_capacity = 0;

    /* Step 18 defaults */
    g_state.engine_state = ENGINE_STATE_IDLE;
    g_state.install_in_progress = 0;
    g_state.install_finished = 0;
    g_state.install_success = 0;
    g_state.install_progress_pct = 0.0f;
    g_state.install_stage_pct = 0.0f;
    g_state.install_current_stage = 0;
    g_state.install_stage_name[0] = '\0';
    g_state.install_current_file[0] = '\0';
    g_state.install_error_code = 0;
    g_state.install_error_msg[0] = '\0';
    g_state.install_bytes_written = 0;
    g_state.install_elapsed_sec = 0;

    /* Step 19 defaults */
    snprintf(g_state.installed_kernel_ver, sizeof(g_state.installed_kernel_ver), "ElseaOS 3.0 (i386)");
    snprintf(g_state.installed_root_fs, sizeof(g_state.installed_root_fs), "ext2 (/dev/sda1)");
    g_state.bootloader_verified = 0;
    g_state.root_fs_verified = 0;
    g_state.kernel_verified = 0;
    g_state.files_verified_count = 0;

    g_state.is_initialized = 1;
}

void installer_register_step_window(int step, lv_obj_t* win) {
    if (step >= 0 && step < INSTALLER_TOTAL_STEPS) {
        step_win_table[step] = win;
    }
}

lv_obj_t* installer_get_step_window(int step) {
    if (step >= 0 && step < INSTALLER_TOTAL_STEPS) {
        return step_win_table[step];
    }
    return NULL;
}

static void modal_close_btn_event_cb(lv_event_t* e) {
    (void)e;
    if (g_unimplemented_modal) {
        lv_obj_add_flag(g_unimplemented_modal, LV_OBJ_FLAG_HIDDEN);
    }
    /* Ensure current step window remains visible */
    if (current_step >= 0 && current_step < INSTALLER_TOTAL_STEPS) {
        lv_obj_t* cur_win = step_win_table[current_step];
        if (cur_win) lv_obj_clear_flag(cur_win, LV_OBJ_FLAG_HIDDEN);
        else if (current_step == 0 && g_installer_win) {
            lv_obj_clear_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void installer_show_unimplemented_dialog(int step, const char* step_name) {
    lv_obj_t* scr = lv_disp_get_scr_act(NULL);

    if (g_unimplemented_modal) {
        lv_obj_clear_flag(g_unimplemented_modal, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    g_unimplemented_modal = lv_obj_create(scr);
    lv_obj_set_size(g_unimplemented_modal, 540, 320);
    lv_obj_center(g_unimplemented_modal);
    lv_obj_set_style_bg_color(g_unimplemented_modal, lv_color_hex(0x0C1220), 0);
    lv_obj_set_style_bg_opa(g_unimplemented_modal, 245, 0);
    lv_obj_set_style_border_color(g_unimplemented_modal, lv_color_hex(0x0088FF), 0);
    lv_obj_set_style_border_width(g_unimplemented_modal, 2, 0);
    lv_obj_set_style_shadow_color(g_unimplemented_modal, lv_color_hex(0x0088FF), 0);
    lv_obj_set_style_shadow_width(g_unimplemented_modal, 40, 0);
    lv_obj_set_style_shadow_spread(g_unimplemented_modal, 5, 0);
    lv_obj_set_style_radius(g_unimplemented_modal, 16, 0);

    /* Badge icon */
    lv_obj_t* icon = lv_label_create(g_unimplemented_modal);
    lv_label_set_text(icon, LV_SYMBOL_WARNING);
    lv_obj_set_style_text_color(icon, lv_color_hex(0xFFAA00), 0);
    lv_obj_set_style_text_font(icon, &lv_font_inter_600_16, 0);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 20);

    /* Title */
    lv_obj_t* title = lv_label_create(g_unimplemented_modal);
    lv_label_set_text(title, "Screen Pending Batch 3");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_inter_600_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 55);

    /* Message */
    lv_obj_t* msg = lv_label_create(g_unimplemented_modal);
    char buf[160];
    snprintf(buf, sizeof(buf), "Step %d (%s) is part of Batch 3 (Installation Execution).\nBatch 2 (Steps 10-14) is active.",
             step, step_name ? step_name : "Next Phase");
    lv_label_set_text(msg, buf);
    lv_obj_set_style_text_color(msg, lv_color_hex(0xA0AABF), 0);
    lv_obj_set_style_text_font(msg, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, 95);

    /* Go Back button */
    lv_obj_t* btn = lv_btn_create(g_unimplemented_modal);
    lv_obj_set_size(btn, 160, 44);
    lv_obj_align(btn, LV_ALIGN_BOTTOM_MID, 0, -25);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1E90FF), 0);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x0055FF), 0);
    lv_obj_set_style_shadow_width(btn, 20, 0);
    lv_obj_set_style_radius(btn, 22, 0);
    lv_obj_add_event_cb(btn, modal_close_btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* btn_lbl = lv_label_create(btn);
    lv_label_set_text(btn_lbl, LV_SYMBOL_LEFT " Return to Step");
    lv_obj_center(btn_lbl);
}

void installer_goto_step(int target_step) {
    if (target_step < 0) target_step = 0;
    if (target_step >= INSTALLER_TOTAL_STEPS) target_step = INSTALLER_TOTAL_STEPS - 1;

    extern void com1_print(const char* s);
    char nav_msg[64];
    snprintf(nav_msg, sizeof(nav_msg), "[NAV] Transition: %d -> %d\n", current_step, target_step);
    com1_print(nav_msg);

    /* Check if target step has an LVGL handler */
    if (step_show_table[target_step] == NULL) {
        installer_show_unimplemented_dialog(target_step, STEP_NAMES[target_step]);
        return;
    }

    /* Hide active step window */
    if (current_step >= 0 && current_step < INSTALLER_TOTAL_STEPS) {
        lv_obj_t* cur_win = step_win_table[current_step];
        if (cur_win) {
            lv_obj_add_flag(cur_win, LV_OBJ_FLAG_HIDDEN);
        } else if (current_step == 0 && g_installer_win) {
            lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        }
    }

    current_step = target_step;

    /* Show target step */
    step_show_table[target_step]();
}

lv_obj_t* installer_create_base_screen(int step_idx, const char* title_text, const char* subtitle_text) {
    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    lv_obj_t* win = lv_obj_create(scr);
    lv_obj_set_size(win, 800, 640);
    lv_obj_center(win);
    lv_obj_set_style_bg_color(win, lv_color_hex(0x060D1C), 0);
    lv_obj_set_style_bg_grad_color(win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(win, 0, 0);
    lv_obj_set_style_pad_all(win, 0, 0);

    /* Step indicator pill */
    lv_obj_t* step_pill = lv_obj_create(win);
    lv_obj_set_size(step_pill, 130, 26);
    lv_obj_align(step_pill, LV_ALIGN_TOP_MID, 0, 16);
    lv_obj_set_style_bg_color(step_pill, lv_color_hex(0x101E36), 0);
    lv_obj_set_style_border_color(step_pill, lv_color_hex(0x1E3A66), 0);
    lv_obj_set_style_border_width(step_pill, 1, 0);
    lv_obj_set_style_radius(step_pill, 13, 0);
    lv_obj_set_style_pad_all(step_pill, 0, 0);

    lv_obj_t* pill_lbl = lv_label_create(step_pill);
    char pill_buf[32];
    snprintf(pill_buf, sizeof(pill_buf), "STEP %d OF 20", step_idx + 1);
    lv_label_set_text(pill_lbl, pill_buf);
    lv_obj_set_style_text_font(pill_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(pill_lbl, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(pill_lbl);

    /* Title */
    lv_obj_t* title = lv_label_create(win);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 48);

    /* Subtitle */
    lv_obj_t* sub = lv_label_create(win);
    lv_label_set_text(sub, subtitle_text);
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x8892B0), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 102);

    installer_register_step_window(step_idx, win);
    return win;
}

void installer_create_nav_footer(lv_obj_t* parent, int step_idx, lv_event_cb_t on_back, lv_event_cb_t on_continue, lv_obj_t** out_cont_btn) {
    lv_obj_t* btn_cont = lv_obj_create(parent);
    lv_obj_set_size(btn_cont, 800, 64);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);
    lv_obj_set_style_pad_all(btn_cont, 0, 0);

    /* Back button */
    if (step_idx > 0) {
        lv_obj_t* back_btn = lv_btn_create(btn_cont);
        lv_obj_set_size(back_btn, 120, 42);
        lv_obj_align(back_btn, LV_ALIGN_LEFT_MID, 40, 0);
        lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x0F1B2E), 0);
        lv_obj_set_style_border_color(back_btn, lv_color_hex(0x223552), 0);
        lv_obj_set_style_border_width(back_btn, 1, 0);
        lv_obj_set_style_radius(back_btn, 21, 0);

        lv_obj_t* back_lbl = lv_label_create(back_btn);
        lv_label_set_text(back_lbl, LV_SYMBOL_LEFT " Back");
        lv_obj_set_style_text_font(back_lbl, &lv_font_inter_500_16, 0);
        lv_obj_set_style_text_color(back_lbl, lv_color_hex(0xC0CDDF), 0);
        lv_obj_center(back_lbl);

        if (on_back) {
            lv_obj_add_event_cb(back_btn, on_back, LV_EVENT_CLICKED, NULL);
        }
    }

    /* Continue button */
    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 140, 42);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -40, 0);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x007AFF), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0055FF), 0);
    lv_obj_set_style_shadow_width(cont_btn, 20, 0);
    lv_obj_set_style_shadow_spread(cont_btn, 2, 0);
    lv_obj_set_style_shadow_opa(cont_btn, 140, 0);
    lv_obj_set_style_radius(cont_btn, 21, 0);

    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Continue " LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(cont_lbl, &lv_font_inter_600_16, 0);
    lv_obj_center(cont_lbl);

    if (on_continue) {
        lv_obj_add_event_cb(cont_btn, on_continue, LV_EVENT_CLICKED, NULL);
    }

    if (out_cont_btn) {
        *out_cont_btn = cont_btn;
    }
}

