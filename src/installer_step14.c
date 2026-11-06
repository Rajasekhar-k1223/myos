#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step14_win = NULL;
static lv_obj_t* sw_high_contrast = NULL;
static lv_obj_t* sw_large_text = NULL;
static lv_obj_t* sw_screen_reader = NULL;
static lv_obj_t* sw_reduce_motion = NULL;
static lv_obj_t* a11y_status_lbl = NULL;

static void update_a11y_feedback(void) {
    if (!a11y_status_lbl) return;
    int hc = sw_high_contrast && lv_obj_has_state(sw_high_contrast, LV_STATE_CHECKED);
    int lt = sw_large_text && lv_obj_has_state(sw_large_text, LV_STATE_CHECKED);
    int sr = sw_screen_reader && lv_obj_has_state(sw_screen_reader, LV_STATE_CHECKED);
    int rm = sw_reduce_motion && lv_obj_has_state(sw_reduce_motion, LV_STATE_CHECKED);

    char buf[128];
    snprintf(buf, sizeof(buf), "Active Profiles: %s%s%s%s",
             hc ? "[High Contrast] " : "",
             lt ? "[Large Text] " : "",
             sr ? "[Screen Reader (Pending TTS)] " : "",
             rm ? "[Reduced Motion] " : "");
    if (!hc && !lt && !sr && !rm) {
        snprintf(buf, sizeof(buf), "Active Profiles: [Standard Interface Mode]");
    }
    lv_label_set_text(a11y_status_lbl, buf);
}

static void sw_change_event_cb(lv_event_t* e) {
    (void)e;
    update_a11y_feedback();
}

static void step14_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(13);
}

static void step14_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();

    if (sw_high_contrast) st->acc_high_contrast = lv_obj_has_state(sw_high_contrast, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_large_text) st->acc_large_text = lv_obj_has_state(sw_large_text, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_screen_reader) st->acc_screen_reader = lv_obj_has_state(sw_screen_reader, LV_STATE_CHECKED) ? 1 : 0;
    if (sw_reduce_motion) st->acc_reduce_motion = lv_obj_has_state(sw_reduce_motion, LV_STATE_CHECKED) ? 1 : 0;

    installer_goto_step(15);
}

static lv_obj_t* create_a11y_card(lv_obj_t* parent, int y_pos, const char* title, const char* desc,
                                  const char* badge, uint32_t badge_clr, int is_checked, lv_obj_t** out_sw) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, 720, 72);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y_pos);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_bg_opa(card, 200, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 10, 0);

    /* Title */
    lv_obj_t* tlbl = lv_label_create(card);
    lv_label_set_text(tlbl, title);
    lv_obj_set_style_text_font(tlbl, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(tlbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(tlbl, LV_ALIGN_TOP_LEFT, 8, 4);

    /* Badge */
    if (badge) {
        lv_obj_t* bg = lv_obj_create(card);
        lv_obj_set_size(bg, LV_SIZE_CONTENT, 22);
        lv_obj_align(bg, LV_ALIGN_TOP_LEFT, 230, 4);
        lv_obj_set_style_bg_color(bg, lv_color_hex(0x101B2B), 0);
        lv_obj_set_style_border_color(bg, lv_color_hex(badge_clr), 0);
        lv_obj_set_style_border_width(bg, 1, 0);
        lv_obj_set_style_radius(bg, 6, 0);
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
    lv_obj_set_size(sw, 52, 28);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -12, 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x223552), 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x0088FF), LV_PART_INDICATOR | LV_STATE_CHECKED);

    if (is_checked) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, sw_change_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    if (out_sw) *out_sw = sw;
    return card;
}

void installer_show_step14(void) {
    if (g_step14_win) {
        lv_obj_clear_flag(g_step14_win, LV_OBJ_FLAG_HIDDEN);
        update_a11y_feedback();
        return;
    }

    g_step14_win = installer_create_base_screen(
        14,
        "Accessibility & Vision",
        "Customize visual contrast, typography scaling, and assistive feedback."
    );

    installer_state_t* st = installer_get_state();

    /* Status & Feedback Bar */
    lv_obj_t* stat_cont = lv_obj_create(g_step14_win);
    lv_obj_set_size(stat_cont, 720, 36);
    lv_obj_align(stat_cont, LV_ALIGN_TOP_MID, 0, 134);
    lv_obj_set_style_bg_color(stat_cont, lv_color_hex(0x0E192E), 0);
    lv_obj_set_style_border_color(stat_cont, lv_color_hex(0x1E3A66), 0);
    lv_obj_set_style_border_width(stat_cont, 1, 0);
    lv_obj_set_style_radius(stat_cont, 8, 0);
    lv_obj_set_style_pad_all(stat_cont, 0, 0);

    lv_obj_t* s_icon = lv_label_create(stat_cont);
    lv_label_set_text(s_icon, LV_SYMBOL_EYE_OPEN);
    lv_obj_set_style_text_color(s_icon, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(s_icon, LV_ALIGN_LEFT_MID, 12, 0);

    a11y_status_lbl = lv_label_create(stat_cont);
    lv_label_set_text(a11y_status_lbl, "Active Profiles: [Standard Interface Mode]");
    lv_obj_set_style_text_font(a11y_status_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(a11y_status_lbl, lv_color_hex(0xC0CDDF), 0);
    lv_obj_align(a11y_status_lbl, LV_ALIGN_LEFT_MID, 36, 0);

    /* Options List */
    lv_obj_t* opt_cont = lv_obj_create(g_step14_win);
    lv_obj_set_size(opt_cont, 720, 360);
    lv_obj_align(opt_cont, LV_ALIGN_TOP_MID, 0, 178);
    lv_obj_set_style_bg_opa(opt_cont, 0, 0);
    lv_obj_set_style_border_width(opt_cont, 0, 0);
    lv_obj_set_style_pad_all(opt_cont, 0, 0);

    /* 1. High Contrast */
    create_a11y_card(
        opt_cont, 0,
        "High Contrast Mode",
        "Enforces sharp borders, deep backgrounds, and high-contrast text.",
        "Visual Assist", 0x00D4FF,
        st->acc_high_contrast, &sw_high_contrast
    );

    /* 2. Large Text & UI Scaling */
    create_a11y_card(
        opt_cont, 82,
        "Large Text & Typography Scaling",
        "Increases font sizes across system dialogs, applications, and desktop.",
        "Ergonomics", 0x10B981,
        st->acc_large_text, &sw_large_text
    );

    /* 3. Screen Reader */
    create_a11y_card(
        opt_cont, 164,
        "Screen Reader (Text-to-Speech)",
        "Spoken audio narration for UI controls. (Requires TTS engine package).",
        "TTS Engine Required", 0xF59E0B,
        st->acc_screen_reader, &sw_screen_reader
    );

    /* 4. Reduced Motion */
    create_a11y_card(
        opt_cont, 246,
        "Reduced Motion & Animations",
        "Disables sliding window animations and transitions for reduced eye strain.",
        "Comfort", 0x8892B0,
        st->acc_reduce_motion, &sw_reduce_motion
    );

    /* Navigation Footer */
    installer_create_nav_footer(g_step14_win, 14, step14_back_event_cb, step14_cont_event_cb, NULL);

    update_a11y_feedback();
}

