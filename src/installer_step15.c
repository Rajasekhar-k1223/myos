#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step15_win = NULL;
static lv_obj_t* sw_enable_ai = NULL;
static lv_obj_t* cb_defer_ai = NULL;
static lv_obj_t* cards_cont = NULL;
static lv_obj_t* runtime_cards[3] = {0};
static lv_obj_t* runtime_checks[3] = {0};
static lv_obj_t* runtime_radios[3] = {0};
static lv_obj_t* warn_box = NULL;
static int selected_runtime = 0;

static const char* rt_names[3] = {
    "Lightweight Local Assistant",
    "Optional Remote AI Integration",
    "Neural Foundation Models (Offline)"
};

static const char* rt_descs[3] = {
    "Native 32-bit rule engine and shell command helper. Instant response with zero latency (<8MB RAM).",
    "Secure outward proxy to remote foundation model APIs via encrypted TLS endpoint (API key post-boot).",
    "Multi-billion parameter neural LLMs (Qwen, Llama). Requires 64-bit kernel extension and 4GB+ RAM."
};

static const char* rt_badges[3] = {
    "32-Bit Native (Ready)",
    "Network Required",
    "Unsupported on 32-Bit"
};

static const uint32_t rt_badge_clrs[3] = {
    0x00D4FF, /* Cyan */
    0x8892B0, /* Slate */
    0xF59E0B  /* Amber Warning */
};

static void update_runtime_selection(int idx) {
    selected_runtime = idx;
    installer_state_t* st = installer_get_state();
    st->ai_runtime_type = idx;

    for (int i = 0; i < 3; i++) {
        if (!runtime_cards[i]) continue;
        int is_sel = (i == idx);

        if (is_sel) {
            lv_obj_set_style_border_color(runtime_cards[i], lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_border_width(runtime_cards[i], 2, 0);
            lv_obj_set_style_bg_color(runtime_cards[i], lv_color_hex(0x102544), 0);
            lv_obj_set_style_bg_opa(runtime_cards[i], 230, 0);
            lv_obj_set_style_shadow_color(runtime_cards[i], lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_shadow_width(runtime_cards[i], 24, 0);
            lv_obj_set_style_shadow_spread(runtime_cards[i], 2, 0);
            lv_obj_set_style_shadow_opa(runtime_cards[i], 120, 0);

            if (runtime_checks[i]) lv_obj_clear_flag(runtime_checks[i], LV_OBJ_FLAG_HIDDEN);
            if (runtime_radios[i]) {
                lv_obj_set_style_bg_color(runtime_radios[i], lv_color_hex(0x0088FF), 0);
                lv_obj_set_style_border_color(runtime_radios[i], lv_color_hex(0x00D4FF), 0);
            }
        } else {
            lv_obj_set_style_border_color(runtime_cards[i], lv_color_hex(0x182438), 0);
            lv_obj_set_style_border_width(runtime_cards[i], 1, 0);
            lv_obj_set_style_bg_color(runtime_cards[i], lv_color_hex(0x0B1220), 0);
            lv_obj_set_style_bg_opa(runtime_cards[i], 170, 0);
            lv_obj_set_style_shadow_width(runtime_cards[i], 0, 0);

            if (runtime_checks[i]) lv_obj_add_flag(runtime_checks[i], LV_OBJ_FLAG_HIDDEN);
            if (runtime_radios[i]) {
                lv_obj_set_style_bg_color(runtime_radios[i], lv_color_hex(0x141E30), 0);
                lv_obj_set_style_border_color(runtime_radios[i], lv_color_hex(0x283850), 0);
            }
        }
    }

    /* Show warning note if user clicks card 2 (neural LLMs) */
    if (warn_box) {
        if (idx == 2) {
            lv_obj_clear_flag(warn_box, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(warn_box, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void update_ai_enabled_state(int enabled) {
    installer_get_state()->ai_enabled = enabled;
    if (cards_cont) {
        if (enabled) {
            lv_obj_clear_state(cards_cont, LV_STATE_DISABLED);
            lv_obj_set_style_opa(cards_cont, 255, 0);
        } else {
            lv_obj_add_state(cards_cont, LV_STATE_DISABLED);
            lv_obj_set_style_opa(cards_cont, 110, 0);
        }
    }
}

static void sw_ai_toggle_event_cb(lv_event_t* e) {
    (void)e;
    int is_on = sw_enable_ai && lv_obj_has_state(sw_enable_ai, LV_STATE_CHECKED);
    update_ai_enabled_state(is_on);
}

static void card_click_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    installer_state_t* st = installer_get_state();
    if (!st->ai_enabled) return; /* Ignore clicks when disabled */
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    update_runtime_selection(idx);
}

static void skip_ai_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();
    st->ai_enabled = 0;
    st->ai_configure_later = 0;
    if (sw_enable_ai) lv_obj_clear_state(sw_enable_ai, LV_STATE_CHECKED);
    update_ai_enabled_state(0);
    installer_goto_step(16);
}

static void step15_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(14);
}

static void step15_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();
    if (sw_enable_ai) {
        st->ai_enabled = lv_obj_has_state(sw_enable_ai, LV_STATE_CHECKED) ? 1 : 0;
    }
    st->ai_runtime_type = selected_runtime;
    if (cb_defer_ai) {
        st->ai_configure_later = lv_obj_has_state(cb_defer_ai, LV_STATE_CHECKED) ? 1 : 0;
    }
    installer_goto_step(16);
}

void installer_show_step15(void) {
    if (g_step15_win) {
        lv_obj_clear_flag(g_step15_win, LV_OBJ_FLAG_HIDDEN);
        installer_register_step_window(15, g_step15_win);
        installer_state_t* st = installer_get_state();
        if (sw_enable_ai) {
            if (st->ai_enabled) lv_obj_add_state(sw_enable_ai, LV_STATE_CHECKED);
            else lv_obj_clear_state(sw_enable_ai, LV_STATE_CHECKED);
        }
        if (cb_defer_ai) {
            if (st->ai_configure_later) lv_obj_add_state(cb_defer_ai, LV_STATE_CHECKED);
            else lv_obj_clear_state(cb_defer_ai, LV_STATE_CHECKED);
        }
        update_ai_enabled_state(st->ai_enabled);
        update_runtime_selection(st->ai_runtime_type);
        return;
    }

    g_step15_win = installer_create_base_screen(
        15,
        "ELSEA AI \xe2\x80\x93 Your Intelligent Operating Experience",
        "Configure on-device intelligent assistance, model compatibility, and modular runtime preferences."
    );
    installer_register_step_window(15, g_step15_win);

    installer_state_t* st = installer_get_state();

    /* 1. Top Sub-Bar: Master Enable Switch + Skip AI Setup Pill */
    lv_obj_t* top_bar = lv_obj_create(g_step15_win);
    lv_obj_set_size(top_bar, 720, 48);
    lv_obj_align(top_bar, LV_ALIGN_TOP_MID, 0, 110);
    lv_obj_set_style_bg_color(top_bar, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_bg_opa(top_bar, 220, 0);
    lv_obj_set_style_border_color(top_bar, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(top_bar, 1, 0);
    lv_obj_set_style_radius(top_bar, 10, 0);
    lv_obj_set_style_pad_all(top_bar, 6, 0);

    lv_obj_t* sw_lbl = lv_label_create(top_bar);
    lv_label_set_text(sw_lbl, "Enable ELSEA AI Integration");
    lv_obj_set_style_text_font(sw_lbl, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(sw_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(sw_lbl, LV_ALIGN_LEFT_MID, 10, 0);

    sw_enable_ai = lv_switch_create(top_bar);
    lv_obj_set_size(sw_enable_ai, 52, 28);
    lv_obj_align(sw_enable_ai, LV_ALIGN_LEFT_MID, 250, 0);
    lv_obj_set_style_bg_color(sw_enable_ai, lv_color_hex(0x223552), 0);
    lv_obj_set_style_bg_color(sw_enable_ai, lv_color_hex(0x0088FF), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw_enable_ai, sw_ai_toggle_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if (st->ai_enabled) lv_obj_add_state(sw_enable_ai, LV_STATE_CHECKED);

    /* Skip AI pill button */
    lv_obj_t* btn_skip = lv_btn_create(top_bar);
    lv_obj_set_size(btn_skip, 126, 30);
    lv_obj_align(btn_skip, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_bg_color(btn_skip, lv_color_hex(0x141E30), 0);
    lv_obj_set_style_border_color(btn_skip, lv_color_hex(0x2A3B54), 0);
    lv_obj_set_style_border_width(btn_skip, 1, 0);
    lv_obj_set_style_radius(btn_skip, 15, 0);
    lv_obj_add_event_cb(btn_skip, skip_ai_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* skp_lbl = lv_label_create(btn_skip);
    lv_label_set_text(skp_lbl, "Skip AI Setup " LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(skp_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(skp_lbl, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(skp_lbl);

    /* 2. Architecture & Memory Status Banner */
    lv_obj_t* banner = lv_obj_create(g_step15_win);
    lv_obj_set_size(banner, 720, 40);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 166);
    lv_obj_set_style_bg_color(banner, lv_color_hex(0x121A2A), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0x243550), 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_radius(banner, 8, 0);
    lv_obj_set_style_pad_all(banner, 4, 0);

    lv_obj_t* b_icon = lv_label_create(banner);
    lv_label_set_text(b_icon, LV_SYMBOL_SETTINGS);
    lv_obj_set_style_text_color(b_icon, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(b_icon, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t* b_text = lv_label_create(banner);
    lv_label_set_text(b_text, "Hardware: i386 Protected Mode | Memory: 2048 MB RAM | Local Rules Engine: Active");
    lv_obj_set_style_text_font(b_text, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(b_text, lv_color_hex(0x8B9AB5), 0);
    lv_obj_align(b_text, LV_ALIGN_LEFT_MID, 36, 0);

    /* 3. Runtime Selection Cards Container */
    cards_cont = lv_obj_create(g_step15_win);
    lv_obj_set_size(cards_cont, 720, 240);
    lv_obj_align(cards_cont, LV_ALIGN_TOP_MID, 0, 214);
    lv_obj_set_style_bg_opa(cards_cont, 0, 0);
    lv_obj_set_style_border_width(cards_cont, 0, 0);
    lv_obj_set_style_pad_all(cards_cont, 0, 0);

    for (int i = 0; i < 3; i++) {
        lv_obj_t* card = lv_obj_create(cards_cont);
        runtime_cards[i] = card;
        lv_obj_set_size(card, 720, 72);
        lv_obj_set_pos(card, 0, i * 80);
        lv_obj_set_style_radius(card, 10, 0);
        lv_obj_set_style_pad_all(card, 8, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, card_click_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        /* Title */
        lv_obj_t* title = lv_label_create(card);
        lv_label_set_text(title, rt_names[i]);
        lv_obj_set_style_text_font(title, &lv_font_inter_600_16, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 10, 3);

        /* Badge */
        lv_obj_t* bg = lv_obj_create(card);
        lv_obj_set_size(bg, LV_SIZE_CONTENT, 20);
        lv_obj_align(bg, LV_ALIGN_TOP_LEFT, 290, 3);
        lv_obj_set_style_bg_color(bg, lv_color_hex(0x101B2B), 0);
        lv_obj_set_style_border_color(bg, lv_color_hex(rt_badge_clrs[i]), 0);
        lv_obj_set_style_border_width(bg, 1, 0);
        lv_obj_set_style_radius(bg, 5, 0);
        lv_obj_set_style_pad_hor(bg, 8, 0);
        lv_obj_set_style_pad_ver(bg, 1, 0);

        lv_obj_t* blbl = lv_label_create(bg);
        lv_label_set_text(blbl, rt_badges[i]);
        lv_obj_set_style_text_font(blbl, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(blbl, lv_color_hex(rt_badge_clrs[i]), 0);
        lv_obj_center(blbl);

        /* Description */
        lv_obj_t* desc = lv_label_create(card);
        lv_label_set_text(desc, rt_descs[i]);
        lv_obj_set_style_text_font(desc, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(desc, lv_color_hex(0x8B9AB5), 0);
        lv_obj_set_width(desc, 610);
        lv_obj_align(desc, LV_ALIGN_BOTTOM_LEFT, 10, -2);

        /* Radio indicator */
        lv_obj_t* radio = lv_obj_create(card);
        runtime_radios[i] = radio;
        lv_obj_set_size(radio, 22, 22);
        lv_obj_align(radio, LV_ALIGN_RIGHT_MID, -12, 0);
        lv_obj_set_style_radius(radio, 11, 0);
        lv_obj_set_style_border_width(radio, 2, 0);
        lv_obj_set_style_pad_all(radio, 0, 0);

        lv_obj_t* check = lv_label_create(radio);
        runtime_checks[i] = check;
        lv_label_set_text(check, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(check, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(check);
    }

    /* 4. Model Compatibility Warning Note (Dynamic on Card 2) */
    warn_box = lv_obj_create(g_step15_win);
    lv_obj_set_size(warn_box, 720, 36);
    lv_obj_align(warn_box, LV_ALIGN_TOP_MID, 0, 462);
    lv_obj_set_style_bg_color(warn_box, lv_color_hex(0x2A1A08), 0);
    lv_obj_set_style_border_color(warn_box, lv_color_hex(0xF59E0B), 0);
    lv_obj_set_style_border_width(warn_box, 1, 0);
    lv_obj_set_style_radius(warn_box, 6, 0);
    lv_obj_set_style_pad_all(warn_box, 4, 0);

    lv_obj_t* w_icon = lv_label_create(warn_box);
    lv_label_set_text(w_icon, LV_SYMBOL_WARNING " Notice:");
    lv_obj_set_style_text_font(w_icon, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(w_icon, lv_color_hex(0xF59E0B), 0);
    lv_obj_align(w_icon, LV_ALIGN_LEFT_MID, 8, 0);

    lv_obj_t* w_msg = lv_label_create(warn_box);
    lv_label_set_text(w_msg, "Modern neural LLMs cannot execute natively in 32-bit mode; model will be deferred to post-boot.");
    lv_obj_set_style_text_font(w_msg, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(w_msg, lv_color_hex(0xFDE68A), 0);
    lv_obj_align(w_msg, LV_ALIGN_LEFT_MID, 80, 0);
    lv_obj_add_flag(warn_box, LV_OBJ_FLAG_HIDDEN);

    /* 5. Defer Option: Configure AI After Installation */
    cb_defer_ai = lv_checkbox_create(g_step15_win);
    lv_checkbox_set_text(cb_defer_ai, "Configure AI preferences and endpoints after installation (First Boot Wizard)");
    lv_obj_set_style_text_font(cb_defer_ai, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(cb_defer_ai, lv_color_hex(0xC0CDDF), 0);
    lv_obj_align(cb_defer_ai, LV_ALIGN_TOP_MID, 0, 506);
    if (st->ai_configure_later) lv_obj_add_state(cb_defer_ai, LV_STATE_CHECKED);

    /* 6. Standard Navigation Footer */
    installer_create_nav_footer(g_step15_win, 15, step15_back_event_cb, step15_cont_event_cb, NULL);

    update_ai_enabled_state(st->ai_enabled);
    update_runtime_selection(st->ai_runtime_type);
}
