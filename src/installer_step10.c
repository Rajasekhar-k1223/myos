#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step10_win = NULL;
static lv_obj_t* app_cards[6] = {0};
static lv_obj_t* app_badges[6] = {0};
static lv_obj_t* app_checks[6] = {0};
static lv_obj_t* count_label = NULL;

static const char* app_names[6] = {
    "Elsea Web Browser",
    "Developer Suite",
    "Elsea Office",
    "Media Player & Studio",
    "Elsea Arcade",
    "System Management"
};

static const char* app_symbols[6] = {
    LV_SYMBOL_DIRECTORY,
    LV_SYMBOL_SETTINGS,
    LV_SYMBOL_FILE,
    LV_SYMBOL_AUDIO,
    LV_SYMBOL_PLAY,
    LV_SYMBOL_LIST
};

static const char* app_descs[6] = {
    "Fast HTML5 browser with tabbed browsing & SSL",
    "C compiler, assembler, debugger, & terminal tools",
    "Document editor, spreadsheet engine, & PDF viewer",
    "High-fidelity audio, video player, & recorder",
    "Snake, Minesweeper, and interactive desktop games",
    "Disk partitioner, sysmon, & hardware diagnostics"
};

static void update_card_style(int idx, int selected) {
    if (!app_cards[idx]) return;

    if (selected) {
        lv_obj_set_style_bg_color(app_cards[idx], lv_color_hex(0x102544), 0);
        lv_obj_set_style_bg_opa(app_cards[idx], 220, 0);
        lv_obj_set_style_border_color(app_cards[idx], lv_color_hex(0x0088FF), 0);
        lv_obj_set_style_border_width(app_cards[idx], 2, 0);
        lv_obj_set_style_shadow_color(app_cards[idx], lv_color_hex(0x0088FF), 0);
        lv_obj_set_style_shadow_width(app_cards[idx], 25, 0);
        lv_obj_set_style_shadow_spread(app_cards[idx], 2, 0);
        lv_obj_set_style_shadow_opa(app_cards[idx], 120, 0);

        if (app_checks[idx]) {
            lv_obj_clear_flag(app_checks[idx], LV_OBJ_FLAG_HIDDEN);
        }
        if (app_badges[idx]) {
            lv_obj_set_style_bg_color(app_badges[idx], lv_color_hex(0x007AFF), 0);
        }
    } else {
        lv_obj_set_style_bg_color(app_cards[idx], lv_color_hex(0x0B1220), 0);
        lv_obj_set_style_bg_opa(app_cards[idx], 170, 0);
        lv_obj_set_style_border_color(app_cards[idx], lv_color_hex(0x182438), 0);
        lv_obj_set_style_border_width(app_cards[idx], 1, 0);
        lv_obj_set_style_shadow_width(app_cards[idx], 0, 0);

        if (app_checks[idx]) {
            lv_obj_add_flag(app_checks[idx], LV_OBJ_FLAG_HIDDEN);
        }
        if (app_badges[idx]) {
            lv_obj_set_style_bg_color(app_badges[idx], lv_color_hex(0x162236), 0);
        }
    }
}

static void refresh_all_cards(void) {
    installer_state_t* st = installer_get_state();
    int sel_states[6] = {
        st->app_browser,
        st->app_devtools,
        st->app_office,
        st->app_media,
        st->app_games,
        st->app_utilities
    };

    int total_sel = 0;
    for (int i = 0; i < 6; i++) {
        update_card_style(i, sel_states[i]);
        if (sel_states[i]) total_sel++;
    }

    if (count_label) {
        char buf[48];
        snprintf(buf, sizeof(buf), "%d of 6 Selected for Installation", total_sel);
        lv_label_set_text(count_label, buf);
    }
}

static void card_click_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    installer_state_t* st = installer_get_state();

    switch (idx) {
        case 0: st->app_browser = !st->app_browser; break;
        case 1: st->app_devtools = !st->app_devtools; break;
        case 2: st->app_office = !st->app_office; break;
        case 3: st->app_media = !st->app_media; break;
        case 4: st->app_games = !st->app_games; break;
        case 5: st->app_utilities = !st->app_utilities; break;
    }
    refresh_all_cards();
}

static void select_all_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    installer_state_t* st = installer_get_state();
    st->app_browser = 1;
    st->app_devtools = 1;
    st->app_office = 1;
    st->app_media = 1;
    st->app_games = 1;
    st->app_utilities = 1;
    refresh_all_cards();
}

static void clear_all_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    installer_state_t* st = installer_get_state();
    st->app_browser = 0;
    st->app_devtools = 0;
    st->app_office = 0;
    st->app_media = 0;
    st->app_games = 0;
    st->app_utilities = 0;
    refresh_all_cards();
}

static void step10_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(9);
}

static void step10_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(11);
}

void installer_show_step10(void) {
    if (g_step10_win) {
        lv_obj_clear_flag(g_step10_win, LV_OBJ_FLAG_HIDDEN);
        refresh_all_cards();
        return;
    }

    g_step10_win = installer_create_base_screen(
        10,
        "Application Selection",
        "Select optional application suites to include with your ElseaOS installation."
    );

    /* Action bar with Select All / Clear All and Counter */
    lv_obj_t* act_bar = lv_obj_create(g_step10_win);
    lv_obj_set_size(act_bar, 720, 38);
    lv_obj_align(act_bar, LV_ALIGN_TOP_MID, 0, 134);
    lv_obj_set_style_bg_opa(act_bar, 0, 0);
    lv_obj_set_style_border_width(act_bar, 0, 0);
    lv_obj_set_style_pad_all(act_bar, 0, 0);

    /* Counter Badge */
    count_label = lv_label_create(act_bar);
    lv_label_set_text(count_label, "5 of 6 Selected for Installation");
    lv_obj_set_style_text_font(count_label, &lv_font_inter_500_16, 0);
    lv_obj_set_style_text_color(count_label, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(count_label, LV_ALIGN_LEFT_MID, 10, 0);

    /* Clear All button */
    lv_obj_t* btn_clear = lv_btn_create(act_bar);
    lv_obj_set_size(btn_clear, 90, 32);
    lv_obj_align(btn_clear, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_clear, lv_color_hex(0x141E30), 0);
    lv_obj_set_style_border_color(btn_clear, lv_color_hex(0x2A3B54), 0);
    lv_obj_set_style_border_width(btn_clear, 1, 0);
    lv_obj_set_style_radius(btn_clear, 16, 0);
    lv_obj_add_event_cb(btn_clear, clear_all_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* clr_lbl = lv_label_create(btn_clear);
    lv_label_set_text(clr_lbl, "Clear All");
    lv_obj_set_style_text_font(clr_lbl, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(clr_lbl, lv_color_hex(0xA0AABF), 0);
    lv_obj_center(clr_lbl);

    /* Select All button */
    lv_obj_t* btn_all = lv_btn_create(act_bar);
    lv_obj_set_size(btn_all, 95, 32);
    lv_obj_align(btn_all, LV_ALIGN_RIGHT_MID, -100, 0);
    lv_obj_set_style_bg_color(btn_all, lv_color_hex(0x141E30), 0);
    lv_obj_set_style_border_color(btn_all, lv_color_hex(0x2A3B54), 0);
    lv_obj_set_style_border_width(btn_all, 1, 0);
    lv_obj_set_style_radius(btn_all, 16, 0);
    lv_obj_add_event_cb(btn_all, select_all_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* all_lbl = lv_label_create(btn_all);
    lv_label_set_text(all_lbl, "Select All");
    lv_obj_set_style_text_font(all_lbl, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(all_lbl, lv_color_hex(0xA0AABF), 0);
    lv_obj_center(all_lbl);

    /* Cards Container (2 columns x 3 rows) */
    lv_obj_t* grid_cont = lv_obj_create(g_step10_win);
    lv_obj_set_size(grid_cont, 720, 370);
    lv_obj_align(grid_cont, LV_ALIGN_TOP_MID, 0, 178);
    lv_obj_set_style_bg_opa(grid_cont, 0, 0);
    lv_obj_set_style_border_width(grid_cont, 0, 0);
    lv_obj_set_style_pad_all(grid_cont, 0, 0);

    for (int i = 0; i < 6; i++) {
        int col = i % 2;
        int row = i / 2;
        int x_pos = (col == 0) ? 0 : 370;
        int y_pos = row * 120;

        lv_obj_t* card = lv_obj_create(grid_cont);
        app_cards[i] = card;
        lv_obj_set_size(card, 350, 108);
        lv_obj_set_pos(card, x_pos, y_pos);
        lv_obj_set_style_radius(card, 12, 0);
        lv_obj_set_style_pad_all(card, 10, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, card_click_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        /* Icon badge */
        lv_obj_t* badge = lv_obj_create(card);
        app_badges[i] = badge;
        lv_obj_set_size(badge, 44, 44);
        lv_obj_align(badge, LV_ALIGN_TOP_LEFT, 4, 4);
        lv_obj_set_style_radius(badge, 10, 0);
        lv_obj_set_style_border_width(badge, 0, 0);
        lv_obj_set_style_pad_all(badge, 0, 0);

        lv_obj_t* icon = lv_label_create(badge);
        lv_label_set_text(icon, app_symbols[i]);
        lv_obj_set_style_text_color(icon, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(icon);

        /* Title */
        lv_obj_t* title = lv_label_create(card);
        lv_label_set_text(title, app_names[i]);
        lv_obj_set_style_text_font(title, &lv_font_inter_600_16, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 58, 6);

        /* Checkmark indicator */
        lv_obj_t* check = lv_label_create(card);
        app_checks[i] = check;
        lv_label_set_text(check, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(check, lv_color_hex(0x00D4FF), 0);
        lv_obj_align(check, LV_ALIGN_TOP_RIGHT, -6, 6);

        /* Description */
        lv_obj_t* desc = lv_label_create(card);
        lv_label_set_text(desc, app_descs[i]);
        lv_obj_set_style_text_font(desc, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(desc, lv_color_hex(0x8B9AB5), 0);
        lv_obj_set_width(desc, 320);
        lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);
        lv_obj_align(desc, LV_ALIGN_BOTTOM_LEFT, 6, -4);
    }

    /* Navigation Footer */
    installer_create_nav_footer(g_step10_win, 10, step10_back_event_cb, step10_cont_event_cb, NULL);

    refresh_all_cards();
}

