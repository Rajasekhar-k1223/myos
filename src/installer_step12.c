#include "installer.h"
#include "tpm.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step12_win = NULL;
static lv_obj_t* sw_fde = NULL;
static lv_obj_t* sw_tpm = NULL;
static lv_obj_t* sw_fw = NULL;
static lv_obj_t* sw_updates = NULL;
static lv_obj_t* sw_secboot = NULL;

static void step12_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(11);
}

static void step12_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();

    if (sw_fde) st->enable_fde = lv_obj_has_state(sw_fde, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_tpm) st->enable_tpm = lv_obj_has_state(sw_tpm, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_fw) st->enable_firewall = lv_obj_has_state(sw_fw, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_updates) st->enable_updates = lv_obj_has_state(sw_updates, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_secboot) st->secure_boot = lv_obj_has_state(sw_secboot, LV_STATE_CHECKED) ? 1 : 0;

    installer_goto_step(13);
}

static lv_obj_t* create_security_row(lv_obj_t* parent, int y_pos, const char* title, const char* desc,
                                     const char* badge_text, uint32_t badge_clr,
                                     int is_enabled, int is_disabled, lv_obj_t** out_sw) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, 720, 68);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y_pos);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_bg_opa(card, 200, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 8, 0);

    /* Title label */
    lv_obj_t* lbl_title = lv_label_create(card);
    lv_label_set_text(lbl_title, title);
    lv_obj_set_style_text_font(lbl_title, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_LEFT, 10, 4);

    /* Hardware / Status Badge */
    if (badge_text) {
        lv_obj_t* badge = lv_obj_create(card);
        lv_obj_set_size(badge, LV_SIZE_CONTENT, 22);
        lv_obj_align(badge, LV_ALIGN_TOP_LEFT, 230, 4);
        lv_obj_set_style_bg_color(badge, lv_color_hex(0x101B2B), 0);
        lv_obj_set_style_border_color(badge, lv_color_hex(badge_clr), 0);
        lv_obj_set_style_border_width(badge, 1, 0);
        lv_obj_set_style_radius(badge, 6, 0);
        lv_obj_set_style_pad_hor(badge, 8, 0);
        lv_obj_set_style_pad_ver(badge, 1, 0);

        lv_obj_t* badge_lbl = lv_label_create(badge);
        lv_label_set_text(badge_lbl, badge_text);
        lv_obj_set_style_text_font(badge_lbl, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(badge_lbl, lv_color_hex(badge_clr), 0);
        lv_obj_center(badge_lbl);
    }

    /* Description */
    lv_obj_t* lbl_desc = lv_label_create(card);
    lv_label_set_text(lbl_desc, desc);
    lv_obj_set_style_text_font(lbl_desc, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(lbl_desc, lv_color_hex(0x8B9AB5), 0);
    lv_obj_set_width(lbl_desc, 560);
    lv_obj_align(lbl_desc, LV_ALIGN_BOTTOM_LEFT, 10, -2);

    /* Switch */
    lv_obj_t* sw = lv_switch_create(card);
    lv_obj_set_size(sw, 52, 28);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -12, 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x223552), 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x0088FF), LV_PART_INDICATOR | LV_STATE_CHECKED);

    if (is_enabled) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    if (is_disabled) {
        lv_obj_add_state(sw, LV_STATE_DISABLED);
        lv_obj_clear_state(sw, LV_STATE_CHECKED);
        lv_obj_set_style_opa(sw, 100, 0);
    }

    if (out_sw) *out_sw = sw;
    return card;
}

void installer_show_step12(void) {
    if (g_step12_win) {
        lv_obj_clear_flag(g_step12_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    g_step12_win = installer_create_base_screen(
        12,
        "Security & Platform Protection",
        "Configure system encryption, cryptographic modules, and firewall policies."
    );

    installer_state_t* st = installer_get_state();

    /* Check Hardware: TPM 2.0 */
    int tpm_found = tpm_is_present();

    /* Top Hardware Diagnostics Banner */
    lv_obj_t* banner = lv_obj_create(g_step12_win);
    lv_obj_set_size(banner, 720, 36);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 134);
    lv_obj_set_style_bg_color(banner, lv_color_hex(0x0E192E), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0x1E3A66), 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_radius(banner, 8, 0);
    lv_obj_set_style_pad_all(banner, 0, 0);

    lv_obj_t* b_icon = lv_label_create(banner);
    lv_label_set_text(b_icon, LV_SYMBOL_SETTINGS);
    lv_obj_set_style_text_color(b_icon, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(b_icon, LV_ALIGN_LEFT_MID, 12, 0);

    lv_obj_t* b_text = lv_label_create(banner);
    char b_buf[128];
    snprintf(b_buf, sizeof(b_buf), "Hardware Status: TPM 2.0 %s | Boot Mode: BIOS/Multiboot (x86)",
             tpm_found ? "Detected" : "Unavailable (Software Fallback)");
    lv_label_set_text(b_text, b_buf);
    lv_obj_set_style_text_font(b_text, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(b_text, lv_color_hex(0xC0CDDF), 0);
    lv_obj_align(b_text, LV_ALIGN_LEFT_MID, 36, 0);

    /* Rows Container */
    lv_obj_t* rows_cont = lv_obj_create(g_step12_win);
    lv_obj_set_size(rows_cont, 720, 380);
    lv_obj_align(rows_cont, LV_ALIGN_TOP_MID, 0, 178);
    lv_obj_set_style_bg_opa(rows_cont, 0, 0);
    lv_obj_set_style_border_width(rows_cont, 0, 0);
    lv_obj_set_style_pad_all(rows_cont, 0, 0);

    /* 1. Full Disk Encryption */
    create_security_row(
        rows_cont, 0,
        "Full Disk Encryption (FDE)",
        "Encrypts disk partitions using AES-256. Password required on boot.",
        "Software AES", 0x00D4FF,
        st->enable_fde, 0, &sw_fde
    );

    /* 2. TPM 2.0 Vault */
    create_security_row(
        rows_cont, 74,
        "TPM 2.0 Cryptographic Vault",
        "Hardware-backed key store and sealed platform measurement.",
        tpm_found ? "Hardware Present" : "Hardware Not Found",
        tpm_found ? 0x10B981 : 0xF59E0B,
        tpm_found ? st->enable_tpm : 0,
        !tpm_found, /* disabled if hardware absent */
        &sw_tpm
    );

    /* 3. ElseaOS Stateful Firewall */
    create_security_row(
        rows_cont, 148,
        "Stateful Network Firewall",
        "Filter unsolicited inbound connections and guard local TCP/UDP ports.",
        "Active Defense", 0x10B981,
        st->enable_firewall, 0, &sw_fw
    );

    /* 4. Automated Security Patches */
    create_security_row(
        rows_cont, 222,
        "Automated Security Updates",
        "Automatically verify and stage verified kernel and driver hotfixes.",
        "Recommended", 0x0088FF,
        st->enable_updates, 0, &sw_updates
    );

    /* 5. Secure Boot */
    create_security_row(
        rows_cont, 296,
        "Platform Secure Boot",
        "Verify bootloader signature before execution (Requires UEFI environment).",
        "Legacy BIOS (Unavailable)", 0x8892B0,
        0, 1, /* Disabled in BIOS mode */
        &sw_secboot
    );

    /* Navigation Footer */
    installer_create_nav_footer(g_step12_win, 12, step12_back_event_cb, step12_cont_event_cb, NULL);
}

