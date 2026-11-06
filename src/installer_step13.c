#include "installer.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step13_win = NULL;
static lv_obj_t* theme_cards[4] = {0};
static lv_obj_t* theme_checks[4] = {0};
static lv_obj_t* theme_radios[4] = {0};

static const char* theme_names[4] = {
    "Dark Aurora",
    "Cyberpunk Neon",
    "Clean Light",
    "Apple Glass"
};

static const char* theme_descs[4] = {
    "Deep space tones with glowing cyan and violet aura.",
    "Obsidian black with vibrant magenta & neon turquoise.",
    "Refined minimalist daylight palette with crisp contrast.",
    "Frosted dark glassmorphism with subtle metallic highlights."
};

/* Color themes for miniature window previews */
static const uint32_t t_win_bg[4]     = { 0x070E1E, 0x08060F, 0xE8ECF2, 0x141518 };
static const uint32_t t_bar_bg[4]     = { 0x0F1C36, 0x180D2A, 0xD0D7E2, 0x22242A };
static const uint32_t t_side_bg[4]    = { 0x0B162C, 0x120820, 0xDDE3ED, 0x1B1D22 };
static const uint32_t t_accent[4]     = { 0x00D4FF, 0xFF007F, 0x0066FF, 0x9EADC8 };

static void update_theme_selection(int sel_idx) {
    for (int i = 0; i < 4; i++) {
        if (!theme_cards[i]) continue;
        int is_sel = (i == sel_idx);

        if (is_sel) {
            lv_obj_set_style_border_color(theme_cards[i], lv_color_hex(0x0088FF), 0);
            lv_obj_set_style_border_width(theme_cards[i], 2, 0);
            lv_obj_set_style_bg_color(theme_cards[i], lv_color_hex(0x102544), 0);
            lv_obj_set_style_bg_opa(theme_cards[i], 220, 0);
            lv_obj_set_style_shadow_color(theme_cards[i], lv_color_hex(0x0088FF), 0);
            lv_obj_set_style_shadow_width(theme_cards[i], 25, 0);
            lv_obj_set_style_shadow_spread(theme_cards[i], 2, 0);
            lv_obj_set_style_shadow_opa(theme_cards[i], 130, 0);

            if (theme_checks[i]) lv_obj_clear_flag(theme_checks[i], LV_OBJ_FLAG_HIDDEN);
            if (theme_radios[i]) {
                lv_obj_set_style_bg_color(theme_radios[i], lv_color_hex(0x0088FF), 0);
                lv_obj_set_style_border_color(theme_radios[i], lv_color_hex(0x00D4FF), 0);
            }
        } else {
            lv_obj_set_style_border_color(theme_cards[i], lv_color_hex(0x182438), 0);
            lv_obj_set_style_border_width(theme_cards[i], 1, 0);
            lv_obj_set_style_bg_color(theme_cards[i], lv_color_hex(0x0B1220), 0);
            lv_obj_set_style_bg_opa(theme_cards[i], 170, 0);
            lv_obj_set_style_shadow_width(theme_cards[i], 0, 0);

            if (theme_checks[i]) lv_obj_add_flag(theme_checks[i], LV_OBJ_FLAG_HIDDEN);
            if (theme_radios[i]) {
                lv_obj_set_style_bg_color(theme_radios[i], lv_color_hex(0x141E30), 0);
                lv_obj_set_style_border_color(theme_radios[i], lv_color_hex(0x283850), 0);
            }
        }
    }
}

static void theme_click_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    installer_get_state()->selected_theme = idx;
    update_theme_selection(idx);
}

static void step13_back_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(12);
}

static void step13_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_goto_step(14);
}

static void build_mini_window(lv_obj_t* parent, int t_idx) {
    lv_obj_t* mini = lv_obj_create(parent);
    lv_obj_set_size(mini, 125, 130);
    lv_obj_align(mini, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_set_style_bg_color(mini, lv_color_hex(t_win_bg[t_idx]), 0);
    lv_obj_set_style_border_color(mini, lv_color_hex(t_accent[t_idx]), 0);
    lv_obj_set_style_border_width(mini, 1, 0);
    lv_obj_set_style_radius(mini, 8, 0);
    lv_obj_set_style_pad_all(mini, 0, 0);

    /* Mini titlebar */
    lv_obj_t* bar = lv_obj_create(mini);
    lv_obj_set_size(bar, 125, 18);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(t_bar_bg[t_idx]), 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);

    /* 3 mini window control dots */
    uint32_t dot_clrs[3] = { 0xFF5F56, 0xFFBD2E, 0x27C93F };
    for (int d = 0; d < 3; d++) {
        lv_obj_t* dot = lv_obj_create(bar);
        lv_obj_set_size(dot, 6, 6);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, 6 + d * 9, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(dot_clrs[d]), 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_set_style_radius(dot, 3, 0);
    }

    /* Mini sidebar */
    lv_obj_t* side = lv_obj_create(mini);
    lv_obj_set_size(side, 30, 112);
    lv_obj_align(side, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_bg_color(side, lv_color_hex(t_side_bg[t_idx]), 0);
    lv_obj_set_style_border_width(side, 0, 0);
    lv_obj_set_style_pad_all(side, 0, 0);

    /* Mini accent badge in workspace */
    lv_obj_t* acc_pill = lv_obj_create(mini);
    lv_obj_set_size(acc_pill, 76, 20);
    lv_obj_align(acc_pill, LV_ALIGN_TOP_RIGHT, -6, 26);
    lv_obj_set_style_bg_color(acc_pill, lv_color_hex(t_accent[t_idx]), 0);
    lv_obj_set_style_bg_opa(acc_pill, 180, 0);
    lv_obj_set_style_border_width(acc_pill, 0, 0);
    lv_obj_set_style_radius(acc_pill, 4, 0);

    /* Mini content bars */
    for (int b = 0; b < 3; b++) {
        lv_obj_t* cbar = lv_obj_create(mini);
        lv_obj_set_size(cbar, 76, 12);
        lv_obj_align(cbar, LV_ALIGN_TOP_RIGHT, -6, 54 + b * 20);
        lv_obj_set_style_bg_color(cbar, lv_color_hex(t_bar_bg[t_idx]), 0);
        lv_obj_set_style_border_width(cbar, 0, 0);
        lv_obj_set_style_radius(cbar, 3, 0);
    }
}

void installer_show_step13(void) {
    if (g_step13_win) {
        lv_obj_clear_flag(g_step13_win, LV_OBJ_FLAG_HIDDEN);
        update_theme_selection(installer_get_state()->selected_theme);
        return;
    }

    g_step13_win = installer_create_base_screen(
        13,
        "Personalize Your Theme",
        "Choose the desktop aesthetic, palette, and window styling for ElseaOS."
    );

    installer_state_t* st = installer_get_state();

    /* 2x2 Grid of Theme Cards */
    lv_obj_t* grid_cont = lv_obj_create(g_step13_win);
    lv_obj_set_size(grid_cont, 730, 390);
    lv_obj_align(grid_cont, LV_ALIGN_TOP_MID, 0, 145);
    lv_obj_set_style_bg_opa(grid_cont, 0, 0);
    lv_obj_set_style_border_width(grid_cont, 0, 0);
    lv_obj_set_style_pad_all(grid_cont, 0, 0);

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int x_pos = (col == 0) ? 0 : 375;
        int y_pos = row * 190;

        lv_obj_t* card = lv_obj_create(grid_cont);
        theme_cards[i] = card;
        lv_obj_set_size(card, 355, 175);
        lv_obj_set_pos(card, x_pos, y_pos);
        lv_obj_set_style_radius(card, 14, 0);
        lv_obj_set_style_pad_all(card, 8, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, theme_click_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        /* Miniature Window Mockup */
        build_mini_window(card, i);

        /* Right Panel: Title, Description, Radio */
        lv_obj_t* rpanel = lv_obj_create(card);
        lv_obj_set_size(rpanel, 205, 155);
        lv_obj_align(rpanel, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_set_style_bg_opa(rpanel, 0, 0);
        lv_obj_set_style_border_width(rpanel, 0, 0);
        lv_obj_set_style_pad_all(rpanel, 4, 0);

        /* Title */
        lv_obj_t* title = lv_label_create(rpanel);
        lv_label_set_text(title, theme_names[i]);
        lv_obj_set_style_text_font(title, &lv_font_inter_600_16, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 6);

        /* Radio Indicator */
        lv_obj_t* radio = lv_obj_create(rpanel);
        theme_radios[i] = radio;
        lv_obj_set_size(radio, 24, 24);
        lv_obj_align(radio, LV_ALIGN_TOP_RIGHT, -4, 4);
        lv_obj_set_style_radius(radio, 12, 0);
        lv_obj_set_style_border_width(radio, 2, 0);
        lv_obj_set_style_pad_all(radio, 0, 0);

        lv_obj_t* check = lv_label_create(radio);
        theme_checks[i] = check;
        lv_label_set_text(check, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(check, lv_color_hex(0xFFFFFF), 0);
        lv_obj_center(check);

        /* Description */
        lv_obj_t* desc = lv_label_create(rpanel);
        lv_label_set_text(desc, theme_descs[i]);
        lv_obj_set_style_text_font(desc, &lv_font_inter_400_16, 0);
        lv_obj_set_style_text_color(desc, lv_color_hex(0x8B9AB5), 0);
        lv_obj_set_width(desc, 195);
        lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);
        lv_obj_align(desc, LV_ALIGN_BOTTOM_LEFT, 0, -6);
    }

    /* Navigation Footer */
    installer_create_nav_footer(g_step13_win, 13, step13_back_event_cb, step13_cont_event_cb, NULL);

    update_theme_selection(st->selected_theme);
}
