#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step16_win = NULL;
static lv_obj_t* sw_telemetry = NULL;
static lv_obj_t* sw_diagnostics = NULL;
static lv_obj_t* sw_error_rep = NULL;
static lv_obj_t* sw_net_priv = NULL;
static lv_obj_t* sw_local_only = NULL;
static lv_obj_t* sw_updates = NULL;

static void step16_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(15);
}

static void step16_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();

    if (sw_telemetry) st->priv_telemetry = lv_obj_has_state(sw_telemetry, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_diagnostics) st->priv_diagnostics = lv_obj_has_state(sw_diagnostics, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_error_rep) st->priv_error_reporting = lv_obj_has_state(sw_error_rep, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_net_priv) st->priv_network_privacy = lv_obj_has_state(sw_net_priv, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_local_only) st->priv_local_only = lv_obj_has_state(sw_local_only, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_updates) st->priv_update_checks = lv_obj_has_state(sw_updates, LV_STATE_CHECKED) ? 1 : 0;

    installer_goto_step(17);
}

static lv_obj_t* create_privacy_card(lv_obj_t* parent, int y_pos, const char* title, const char* desc,
                                     const char* badge, uint32_t badge_clr, int is_checked, lv_obj_t** out_sw) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, 720, 56);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y_pos);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_bg_opa(card, 210, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 6, 0);

    /* Title */
    lv_obj_t* tlbl = lv_label_create(card);
    lv_label_set_text(tlbl, title);
    lv_obj_set_style_text_font(tlbl, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(tlbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(tlbl, LV_ALIGN_TOP_LEFT, 8, 2);

    /* Status Badge */
    if (badge) {
        lv_obj_t* bg = lv_obj_create(card);
        lv_obj_set_size(bg, LV_SIZE_CONTENT, 20);
        lv_obj_align(bg, LV_ALIGN_TOP_LEFT, 260, 2);
        lv_obj_set_style_bg_color(bg, lv_color_hex(0x101B2B), 0);
        lv_obj_set_style_border_color(bg, lv_color_hex(badge_clr), 0);
        lv_obj_set_style_border_width(bg, 1, 0);
        lv_obj_set_style_radius(bg, 5, 0);
        lv_obj_set_style_pad_hor(bg, 8, 0);
        lv_obj_set_style_pad_ver(bg, 1, 0);

        lv_obj_t* blbl = lv_label_create(bg);
        lv_label_set_text(blbl, badge);
        lv_obj_set_style_text_font(blbl, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(blbl, lv_color_hex(badge_clr), 0);
        lv_obj_center(blbl);
    }

    /* Description */
    lv_obj_t* dlbl = lv_label_create(card);
    lv_label_set_text(dlbl, desc);
    lv_obj_set_style_text_font(dlbl, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(dlbl, lv_color_hex(0x8B9AB5), 0);
    lv_obj_set_width(dlbl, 560);
    lv_obj_align(dlbl, LV_ALIGN_BOTTOM_LEFT, 8, -2);

    /* Switch */
    lv_obj_t* sw = lv_switch_create(card);
    lv_obj_set_size(sw, 50, 26);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x223552), 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x0088FF), LV_PART_INDICATOR | LV_STATE_CHECKED);

    if (is_checked) lv_obj_add_state(sw, LV_STATE_CHECKED);

    if (out_sw) *out_sw = sw;
    return card;
}

void installer_show_step16(void) {
    if (g_step16_win) {
        lv_obj_clear_flag(g_step16_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(16, g_step16_win);
        installer_state_t* st = installer_get_state();
        if (sw_telemetry) {
            if (st->priv_telemetry) lv_obj_add_state(sw_telemetry, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_telemetry, LV_STATE_CHECKED);
        }
        if (sw_diagnostics) {
            if (st->priv_diagnostics) lv_obj_add_state(sw_diagnostics, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_diagnostics, LV_STATE_CHECKED);
        }
        if (sw_error_rep) {
            if (st->priv_error_reporting) lv_obj_add_state(sw_error_rep, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_error_rep, LV_STATE_CHECKED);
        }
        if (sw_net_priv) {
            if (st->priv_network_privacy) lv_obj_add_state(sw_net_priv, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_net_priv, LV_STATE_CHECKED);
        }
        if (sw_local_only) {
            if (st->priv_local_only) lv_obj_add_state(sw_local_only, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_local_only, LV_STATE_CHECKED);
        }
        if (sw_updates) {
            if (st->priv_update_checks) lv_obj_add_state(sw_updates, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_updates, LV_STATE_CHECKED);
        }
        return;
    }

    g_step16_win = installer_create_base_screen(
        16,
        "Privacy & Diagnostics Governance",
        "ElseaOS respects user sovereignty. External telemetry and tracking are disabled by default."
    );
    installer_register_step_window(16, g_step16_win);

    installer_state_t* st = installer_get_state();

    /* Zero-Telemetry Guarantee Banner */
    lv_obj_t* banner = lv_obj_create(g_step16_win);
    lv_obj_set_size(banner, 720, 36);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 108);
    lv_obj_set_style_bg_color(banner, lv_color_hex(0x0E1F1A), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0x1B5E43), 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_radius(banner, 8, 0);
    lv_obj_set_style_pad_all(banner, 0, 0);

    lv_obj_t* b_icon = lv_label_create(banner);
    lv_label_set_text(b_icon, LV_SYMBOL_OK);
    lv_obj_set_style_text_color(b_icon, lv_color_hex(0x10B981), 0);
    lv_obj_align(b_icon, LV_ALIGN_LEFT_MID, 12, 0);

    lv_obj_t* b_text = lv_label_create(banner);
    lv_label_set_text(b_text, "Privacy Policy: Zero tracking pixels, telemetry, or profiling. Data remains on local device.");
    lv_obj_set_style_text_font(b_text, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(b_text, lv_color_hex(0x86EFAC), 0);
    lv_obj_align(b_text, LV_ALIGN_LEFT_MID, 36, 0);

    /* 6 Privacy & Diagnostic Cards */
    lv_obj_t* list_cont = lv_obj_create(g_step16_win);
    lv_obj_set_size(list_cont, 720, 370);
    lv_obj_align(list_cont, LV_ALIGN_TOP_MID, 0, 150);
    lv_obj_set_style_bg_opa(list_cont, 0, 0);
    lv_obj_set_style_border_width(list_cont, 0, 0);
    lv_obj_set_style_pad_all(list_cont, 0, 0);

    /* 1. Anonymous Telemetry (Disabled by default) */
    create_privacy_card(
        list_cont, 0,
        "Anonymous Usage Telemetry",
        "Share non-identifying aggregate application usage patterns to improve ElseaOS.",
        "Disabled", 0x8892B0,
        st->priv_telemetry, &sw_telemetry
    );

    /* 2. Diagnostic Panic Dumps (Disabled by default) */
    create_privacy_card(
        list_cont, 60,
        "Diagnostic Reports",
        "Record hardware panic dumps, register faults, and driver traces to local disk.",
        "Disabled", 0x8892B0,
        st->priv_diagnostics, &sw_diagnostics
    );

    /* 3. Automatic Error Reporting (Disabled by default) */
    create_privacy_card(
        list_cont, 120,
        "Automatic Error Reporting",
        "Send sanitized kernel backtraces to developers upon system recovery.",
        "Disabled", 0x8892B0,
        st->priv_error_reporting, &sw_error_rep
    );

    /* 4. Network Privacy Shield (Active by default) */
    create_privacy_card(
        list_cont, 180,
        "Network Privacy Shield",
        "Enforce strict egress firewall filtering against silent background connections.",
        "Active Defense", 0x10B981,
        st->priv_network_privacy, &sw_net_priv
    );

    /* 5. Local-Only Processing Guarantee (Active by default) */
    create_privacy_card(
        list_cont, 240,
        "Local-Only Data Processing",
        "Guarantees personal documents, assistant queries, and keys never exit device.",
        "Enforced", 0x10B981,
        st->priv_local_only, &sw_local_only
    );

    /* 6. Automatic Update Checks (Disabled by default) */
    create_privacy_card(
        list_cont, 300,
        "Automatic Update Checks",
        "Periodically query official ElseaOS package repository for security errata.",
        "Disabled", 0x8892B0,
        st->priv_update_checks, &sw_updates
    );

    /* Explicit Consent Note */
    lv_obj_t* note = lv_label_create(g_step16_win);
    lv_label_set_text(note, LV_SYMBOL_EYE_OPEN " Explicit Consent: No telemetry or diagnostic logs will be transmitted without explicit opt-in.");
    lv_obj_set_style_text_font(note, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(note, lv_color_hex(0x6EE7B7), 0);
    lv_obj_align(note, LV_ALIGN_TOP_MID, 0, 526);

    /* Navigation Footer */
    installer_create_nav_footer(g_step16_win, 16, step16_back_event_cb, step16_cont_event_cb, NULL);
}
