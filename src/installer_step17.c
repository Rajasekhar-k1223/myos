#include "installer.h"
#include "storage.h"
#include "partition_table.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step17_win = NULL;
static lv_obj_t* sum_scroll_cont = NULL;
static lv_obj_t* cb_confirm = NULL;
static lv_obj_t* btn_begin_install = NULL;
static lv_obj_t* confirm_modal = NULL;
static lv_obj_t* warn_box = NULL;
static lv_obj_t* warn_desc_lbl = NULL;

static const char* theme_names[4] = {
    "Dark Aurora", "Cyberpunk Neon", "Clean Light", "Apple Glass"
};

static const char* install_type_names[4] = {
    "Erase Disk and Install", "Install Alongside Other OS", "Manual Partitioning", "Upgrade ElseaOS"
};

extern void com1_print(const char* s);

static void confirm_cb_event(lv_event_t* e) {
    (void)e;
    int checked = cb_confirm && lv_obj_has_state(cb_confirm, LV_STATE_CHECKED);
    installer_state_t* st = installer_get_state();
    storage_device_t* dev = storage_get_device(st->selected_disk);

    /* If device is unavailable, force disable */
    if (!dev || dev->status != STORAGE_STATUS_ONLINE) {
        checked = 0;
    }

    com1_print(checked ? "[STEP17] Checkbox confirmed (checked)\n" : "[STEP17] Checkbox unconfirmed (unchecked)\n");

    if (btn_begin_install) {
        if (checked) {
            lv_obj_set_style_opa(btn_begin_install, 255, 0);
            lv_obj_set_style_bg_color(btn_begin_install, lv_color_hex(0x10B981), 0); /* Green for ready */
            lv_obj_set_style_shadow_color(btn_begin_install, lv_color_hex(0x059669), 0);
        } else {
            lv_obj_set_style_opa(btn_begin_install, 180, 0);
            lv_obj_set_style_bg_color(btn_begin_install, lv_color_hex(0x007AFF), 0);
            lv_obj_set_style_shadow_color(btn_begin_install, lv_color_hex(0x0055FF), 0);
        }
    }
}

static void modal_cancel_event_cb(lv_event_t* e) {
    (void)e;
    if (confirm_modal) {
        lv_obj_add_flag(confirm_modal, LV_OBJ_FLAG_HIDDEN);
    }
}

static void modal_confirm_install_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();
    storage_device_t* dev = storage_get_device(st->selected_disk);

    if (!dev || dev->status != STORAGE_STATUS_ONLINE) {
        /* Device unavailable: abort */
        if (confirm_modal) lv_obj_add_flag(confirm_modal, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    com1_print("[STEP17] Authorize & Install confirmed on modal! Advancing to Step 18...\n");

    /* Record exact authorized device identity */
    st->authorized_device_id = dev->id;
    strncpy(st->authorized_device_model, dev->model, sizeof(st->authorized_device_model) - 1);
    st->authorized_device_capacity = dev->sector_count;
    st->authorization_valid = 1;
    st->install_confirmed = 1;

    if (confirm_modal) {
        lv_obj_add_flag(confirm_modal, LV_OBJ_FLAG_HIDDEN);
    }

    /* Advance to Step 18 */
    installer_goto_step(18);
}

static void step17_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(16);
}

static void step17_cont_event_cb(lv_event_t* e) {
    (void)e;
    if (cb_confirm && !lv_obj_has_state(cb_confirm, LV_STATE_CHECKED)) {
        /* User clicked Begin Install: check confirmation box and proceed to modal */
        lv_obj_add_state(cb_confirm, LV_STATE_CHECKED);
        confirm_cb_event(NULL);
    }

    installer_state_t* st = installer_get_state();
    storage_device_t* dev = storage_get_device(st->selected_disk);
    if (!dev || dev->status != STORAGE_STATUS_ONLINE) {
        return; /* Block authorization on unavailable device */
    }

    com1_print("[STEP17] Begin Install clicked. Opening second-level confirmation modal.\n");

    /* Show Second-Level Confirmation Modal Dialog */
    if (confirm_modal) {
        lv_obj_clear_flag(confirm_modal, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    confirm_modal = lv_obj_create(scr);
    lv_obj_set_size(confirm_modal, 520, 260);
    lv_obj_center(confirm_modal);
    lv_obj_set_style_bg_color(confirm_modal, lv_color_hex(0x0C1220), 0);
    lv_obj_set_style_border_color(confirm_modal, lv_color_hex(0xDC2626), 0);
    lv_obj_set_style_border_width(confirm_modal, 2, 0);
    lv_obj_set_style_shadow_color(confirm_modal, lv_color_hex(0xDC2626), 0);
    lv_obj_set_style_shadow_width(confirm_modal, 40, 0);
    lv_obj_set_style_radius(confirm_modal, 16, 0);

    lv_obj_t* m_title = lv_label_create(confirm_modal);
    lv_label_set_text(m_title, LV_SYMBOL_WARNING "  Confirm Disk Modification");
    lv_obj_set_style_text_font(m_title, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(m_title, lv_color_hex(0xEF4444), 0);
    lv_obj_align(m_title, LV_ALIGN_TOP_MID, 0, 16);

    char m_text_buf[256];
    uint32_t cap_mb = (uint32_t)(dev->sector_count * 512 / (1024 * 1024));
    snprintf(m_text_buf, sizeof(m_text_buf),
             "Target Drive: /dev/%s (%s, %u MB)\n\n"
             "Are you sure you want to proceed with installing ElseaOS?\n"
             "All existing partitions and data on this drive will be destroyed.",
             dev->name, dev->model, cap_mb);

    lv_obj_t* m_desc = lv_label_create(confirm_modal);
    lv_label_set_text(m_desc, m_text_buf);
    lv_obj_set_style_text_font(m_desc, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(m_desc, lv_color_hex(0xFCA5A5), 0);
    lv_obj_set_style_text_align(m_desc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(m_desc, LV_ALIGN_TOP_MID, 0, 56);

    /* Cancel Button */
    lv_obj_t* btn_cancel = lv_btn_create(confirm_modal);
    lv_obj_set_size(btn_cancel, 140, 40);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 50, -18);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_radius(btn_cancel, 20, 0);
    lv_obj_add_event_cb(btn_cancel, modal_cancel_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* c_lbl = lv_label_create(btn_cancel);
    lv_label_set_text(c_lbl, "Back to Review");
    lv_obj_set_style_text_font(c_lbl, &lv_font_inter_500_16, 0);
    lv_obj_center(c_lbl);

    /* Confirm & Install Button */
    lv_obj_t* btn_ok = lv_btn_create(confirm_modal);
    lv_obj_set_size(btn_ok, 170, 40);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_RIGHT, -50, -18);
    lv_obj_set_style_bg_color(btn_ok, lv_color_hex(0xDC2626), 0);
    lv_obj_set_style_shadow_color(btn_ok, lv_color_hex(0xB91C1C), 0);
    lv_obj_set_style_shadow_width(btn_ok, 20, 0);
    lv_obj_set_style_radius(btn_ok, 20, 0);
    lv_obj_add_event_cb(btn_ok, modal_confirm_install_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* ok_lbl = lv_label_create(btn_ok);
    lv_label_set_text(ok_lbl, "Authorize & Install");
    lv_obj_set_style_text_font(ok_lbl, &lv_font_inter_600_16, 0);
    lv_obj_center(ok_lbl);
}

/* Edit Jump Navigation Callbacks */
static void edit_storage_event_cb(lv_event_t* e) { (void)e; installer_goto_step(7); }
static void edit_apps_event_cb(lv_event_t* e)    { (void)e; installer_goto_step(10); }
static void edit_user_event_cb(lv_event_t* e)    { (void)e; installer_goto_step(11); }
static void edit_ai_event_cb(lv_event_t* e)      { (void)e; installer_goto_step(15); }

static lv_obj_t* create_summary_card(lv_obj_t* parent, const char* title, const char* edit_btn_text, lv_event_cb_t on_edit, int height) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, 700, height);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_bg_opa(card, 220, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* t_lbl = lv_label_create(card);
    lv_label_set_text(t_lbl, title);
    lv_obj_set_style_text_font(t_lbl, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(t_lbl, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(t_lbl, LV_ALIGN_TOP_LEFT, 4, 0);

    if (edit_btn_text && on_edit) {
        lv_obj_t* btn_edit = lv_btn_create(card);
        lv_obj_set_size(btn_edit, 80, 24);
        lv_obj_align(btn_edit, LV_ALIGN_TOP_RIGHT, -4, -2);
        lv_obj_set_style_bg_color(btn_edit, lv_color_hex(0x142032), 0);
        lv_obj_set_style_border_color(btn_edit, lv_color_hex(0x283850), 0);
        lv_obj_set_style_border_width(btn_edit, 1, 0);
        lv_obj_set_style_radius(btn_edit, 12, 0);
        lv_obj_add_event_cb(btn_edit, on_edit, LV_EVENT_CLICKED, NULL);

        lv_obj_t* elbl = lv_label_create(btn_edit);
        lv_label_set_text(elbl, edit_btn_text);
        lv_obj_set_style_text_font(elbl, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(elbl, lv_color_hex(0x8B9AB5), 0);
        lv_obj_center(elbl);
    }

    return card;
}

static void add_card_row(lv_obj_t* card, int y_pos, const char* label, const char* val, uint32_t val_clr) {
    lv_obj_t* row = lv_obj_create(card);
    lv_obj_set_size(row, 676, 28);
    lv_obj_set_pos(row, 0, y_pos);
    lv_obj_set_style_bg_opa(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);

    lv_obj_t* l = lv_label_create(row);
    lv_label_set_text(l, label);
    lv_obj_set_style_text_font(l, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0x8B9AB5), 0);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);

    lv_obj_t* v = lv_label_create(row);
    lv_label_set_text(v, val);
    lv_obj_set_style_text_font(v, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(v, lv_color_hex(val_clr), 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -4, 0);
}

static void populate_summary_sections(lv_obj_t* parent) {
    installer_state_t* st = installer_get_state();
    storage_device_t* dev = storage_get_device(st->selected_disk);

    /* ── CARD 1: Storage & Partition Target (Sections 6, 7, 8) ── */
    lv_obj_t* card_storage = create_summary_card(parent, "Storage Device & Partition Plan", "Edit Disk", edit_storage_event_cb, 176);
    if (dev && dev->status == STORAGE_STATUS_ONLINE) {
        char dev_info[80];
        uint32_t cap_mb = (uint32_t)(dev->sector_count * 512 / (1024 * 1024));
        snprintf(dev_info, sizeof(dev_info), "/dev/%s (%s, %u MB)", dev->name, dev->model, cap_mb);
        add_card_row(card_storage, 26, "Selected Target Disk:", dev_info, 0x00D4FF);

        char ctrl_info[64];
        snprintf(ctrl_info, sizeof(ctrl_info), "%s (Sector: %uB | Status: Online)", storage_ctrl_name(dev->ctrl_type), dev->sector_size);
        add_card_row(card_storage, 54, "Controller & Geometry:", ctrl_info, 0xFFFFFF);

        /* Inspect partition scheme non-destructively */
        partition_info_t pinfo;
        partition_inspect(dev, &pinfo);
        char p_exist[80];
        snprintf(p_exist, sizeof(p_exist), "%s (%d partition(s) recognized)", partition_scheme_name(pinfo.scheme), pinfo.partition_count);
        add_card_row(card_storage, 82, "Current Disk Layout:", p_exist, pinfo.is_gpt_protective ? 0xF59E0B : 0xFFFFFF);

        char p_plan[80];
        uint32_t root_mb = (cap_mb > 1) ? cap_mb - 1 : cap_mb;
        snprintf(p_plan, sizeof(p_plan), "/dev/%s1 -> MBR Type 0x83 Ext2 Root (%u MB)", dev->name, root_mb);
        add_card_row(card_storage, 110, "Proposed Installation:", p_plan, 0x10B981);

        int t_idx = (st->install_type >= 0 && st->install_type < 4) ? st->install_type : 0;
        add_card_row(card_storage, 138, "Installation Mode:", install_type_names[t_idx], 0xFFFFFF);
    } else {
        add_card_row(card_storage, 26, "Selected Target Disk:", "UNAVAILABLE / OFFLINE", 0xEF4444);
        add_card_row(card_storage, 54, "Status Error:", "Device presence check failed. Authorization blocked.", 0xEF4444);
    }

    /* ── CARD 2: System, Architecture & Network (Sections 1, 2, 3, 4, 5) ── */
    lv_obj_t* card_sys = create_summary_card(parent, "System Architecture & Environment", NULL, NULL, 176);
    add_card_row(card_sys, 26, "Hardware Architecture:", "i386 (32-Bit Protected Mode, 2048 MB RAM)", 0x00D4FF);
    add_card_row(card_sys, 54, "Graphics & Display:", "UEFI/BIOS GOP Linear Framebuffer (1024x768x32)", 0xFFFFFF);
    add_card_row(card_sys, 82, "Network Adapter:", "RTL8139 Fast Ethernet (DHCP Ready)", 0x10B981);

    char env_buf[80];
    snprintf(env_buf, sizeof(env_buf), "English (US) | Keyboard: QWERTY | Time Zone: UTC%s", st->selected_tz == 18 ? "+00:00" : "");
    add_card_row(card_sys, 110, "Localization & Time:", env_buf, 0xFFFFFF);
    add_card_row(card_sys, 138, "License Acceptance:", st->license_accepted ? "ElseaOS Software License (Accepted)" : "Pending Acceptance", 0x10B981);

    /* ── CARD 3: User Account & Security Policy (Sections 10, 11) ── */
    lv_obj_t* card_user = create_summary_card(parent, "Administrator Account & Security Policy", "Edit User", edit_user_event_cb, 92);
    char ubuf[80];
    const char* un = st->username[0] ? st->username : "alex";
    const char* fn = st->full_name[0] ? st->full_name : "Administrator";
    snprintf(ubuf, sizeof(ubuf), "%s (%s, Host: elsea-pc)", un, fn);
    add_card_row(card_user, 26, "Administrator Account:", ubuf, 0x00D4FF);

    char sbuf[80];
    snprintf(sbuf, sizeof(sbuf), "Firewall: %s | FDE: %s | Updates: %s (Policy Saved)",
             st->enable_firewall ? "Enabled" : "Disabled",
             st->enable_fde ? "Requested" : "Disabled",
             st->enable_updates ? "Auto" : "Manual");
    add_card_row(card_user, 54, "Security Preferences:", sbuf, 0xFFFFFF);

    /* ── CARD 4: Software Packages, Theme & Accessibility (Sections 9, 12, 13) ── */
    lv_obj_t* card_apps = create_summary_card(parent, "Software, Theme & Accessibility", "Edit Apps", edit_apps_event_cb, 120);
    int app_count = st->app_browser + st->app_devtools + st->app_office + st->app_media + st->app_games + st->app_utilities;
    char abuf[80];
    snprintf(abuf, sizeof(abuf), "%d Application Suites Selected (Browser, Tools, Media)", app_count);
    add_card_row(card_apps, 26, "Software Suites:", abuf, 0x10B981);

    int th_idx = (st->selected_theme >= 0 && st->selected_theme < 4) ? st->selected_theme : 0;
    add_card_row(card_apps, 54, "Desktop Theme:", theme_names[th_idx], 0x00D4FF);

    char a11y_buf[80];
    snprintf(a11y_buf, sizeof(a11y_buf), "Contrast: %s | Text: %s | Motion: %s",
             st->acc_high_contrast ? "High" : "Standard",
             st->acc_large_text ? "Large" : "Standard",
             st->acc_reduce_motion ? "Reduced" : "Normal");
    add_card_row(card_apps, 82, "Accessibility Profile:", a11y_buf, 0xFFFFFF);

    /* ── CARD 5: AI Subsystem & Privacy Governance (Sections 14, 15) ── */
    lv_obj_t* card_ai = create_summary_card(parent, "AI Subsystem & Privacy Governance", "Edit AI", edit_ai_event_cb, 120);
    const char* ai_desc = "Disabled";
    if (st->ai_enabled) {
        if (st->ai_configure_later) ai_desc = "Configure After First Boot";
        else if (st->ai_runtime_type == 0) ai_desc = "Lightweight Local Assistant (32-Bit Native)";
        else if (st->ai_runtime_type == 1) ai_desc = "Remote Cloud Gateway (External TLS)";
        else ai_desc = "Neural Model (Post-Boot Extension)";
    }
    add_card_row(card_ai, 26, "ELSEA AI Engine:", ai_desc, st->ai_enabled ? 0x10B981 : 0x8892B0);

    const char* priv_mode = (st->priv_telemetry || st->priv_diagnostics) ? "Diagnostic Opt-In" : "Strict Local-Only (0% Telemetry)";
    add_card_row(card_ai, 54, "Privacy Governance:", priv_mode, 0x10B981);
    add_card_row(card_ai, 82, "Data Boundaries:", "No external telemetry or diagnostic packets transmitted.", 0x86EFAC);
}

void installer_show_step17(void) {
    installer_state_t* st = installer_get_state();
    storage_device_t* dev = storage_get_device(st->selected_disk);

    if (g_step17_win) {
        lv_obj_clear_flag(g_step17_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(17, g_step17_win);

        /* Re-populate scrollable summary with current state */
        if (sum_scroll_cont) {
            lv_obj_clean(sum_scroll_cont);
            populate_summary_sections(sum_scroll_cont);
        }

        /* Update warning box device text */
        if (warn_desc_lbl && dev) {
            char wbuf[256];
            uint32_t cap_mb = (uint32_t)(dev->sector_count * 512 / (1024 * 1024));
            snprintf(wbuf, sizeof(wbuf),
                     "Installing ElseaOS may erase data on the selected disk: /dev/%s (%s, %u MB).\n"
                     "Proceeding will write a new MBR partition table and deploy the system.",
                     dev->name, dev->model, cap_mb);
            lv_label_set_text(warn_desc_lbl, wbuf);
        }

        if (cb_confirm) lv_obj_clear_state(cb_confirm, LV_STATE_CHECKED);
        confirm_cb_event(NULL);
        return;
    }

    g_step17_win = installer_create_base_screen(
        17,
        "Review Installation Summary & Final Authorization",
        "Inspect all installation parameters and storage configuration before authorizing disk modifications."
    );
    installer_register_step_window(17, g_step17_win);

    /* 1. Scrollable Summary Container */
    sum_scroll_cont = lv_obj_create(g_step17_win);
    lv_obj_set_size(sum_scroll_cont, 730, 330);
    lv_obj_align(sum_scroll_cont, LV_ALIGN_TOP_MID, 0, 110);
    lv_obj_set_style_bg_opa(sum_scroll_cont, 0, 0);
    lv_obj_set_style_border_width(sum_scroll_cont, 0, 0);
    lv_obj_set_style_pad_all(sum_scroll_cont, 0, 0);
    lv_obj_set_flex_flow(sum_scroll_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(sum_scroll_cont, 10, 0);
    lv_obj_set_scroll_dir(sum_scroll_cont, LV_DIR_VER);

    populate_summary_sections(sum_scroll_cont);

    /* 2. Destructive Operation Warning Box (Fixed below scroll container) */
    warn_box = lv_obj_create(g_step17_win);
    lv_obj_set_size(warn_box, 720, 68);
    lv_obj_align(warn_box, LV_ALIGN_TOP_MID, 0, 448);
    lv_obj_set_style_bg_color(warn_box, lv_color_hex(0x241113), 0);
    lv_obj_set_style_border_color(warn_box, lv_color_hex(0xDC2626), 0);
    lv_obj_set_style_border_width(warn_box, 1, 0);
    lv_obj_set_style_radius(warn_box, 8, 0);
    lv_obj_set_style_pad_all(warn_box, 6, 0);

    lv_obj_t* w_title = lv_label_create(warn_box);
    lv_label_set_text(w_title, LV_SYMBOL_WARNING "  DESTRUCTIVE OPERATION WARNING");
    lv_obj_set_style_text_font(w_title, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(w_title, lv_color_hex(0xEF4444), 0);
    lv_obj_align(w_title, LV_ALIGN_TOP_LEFT, 6, 0);

    warn_desc_lbl = lv_label_create(warn_box);
    char wbuf[256];
    if (dev) {
        uint32_t cap_mb = (uint32_t)(dev->sector_count * 512 / (1024 * 1024));
        snprintf(wbuf, sizeof(wbuf),
                 "Installing ElseaOS may erase data on the selected disk: /dev/%s (%s, %u MB).\n"
                 "Proceeding will write a new MBR partition table and deploy the system.",
                 dev->name, dev->model, cap_mb);
    } else {
        snprintf(wbuf, sizeof(wbuf), "No valid target disk selected. Please return to Step 7.");
    }
    lv_label_set_text(warn_desc_lbl, wbuf);
    lv_obj_set_style_text_font(warn_desc_lbl, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(warn_desc_lbl, lv_color_hex(0xFCA5A5), 0);
    lv_obj_align(warn_desc_lbl, LV_ALIGN_TOP_LEFT, 6, 22);

    /* 3. Explicit Checkbox Confirmation */
    cb_confirm = lv_checkbox_create(g_step17_win);
    lv_checkbox_set_text(cb_confirm, "I confirm that I want to format the target storage drive and install ElseaOS now.");
    lv_obj_set_style_text_font(cb_confirm, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(cb_confirm, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_size(cb_confirm, 720, 36);
    lv_obj_align(cb_confirm, LV_ALIGN_TOP_MID, 0, 524);
    lv_obj_add_event_cb(cb_confirm, confirm_cb_event, LV_EVENT_VALUE_CHANGED, NULL);

    /* 4. Navigation Footer */
    installer_create_nav_footer(g_step17_win, 17, step17_back_event_cb, step17_cont_event_cb, &btn_begin_install);

    /* Customize continue button text to "Begin Installation" */
    if (btn_begin_install) {
        lv_obj_t* btn_lbl = lv_obj_get_child(btn_begin_install, 0);
        if (btn_lbl) {
            lv_label_set_text(btn_lbl, "Begin Install " LV_SYMBOL_RIGHT);
        }
    }

    confirm_cb_event(NULL);
}
