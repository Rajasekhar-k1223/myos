#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern void* g_installer_win;
static lv_obj_t* g_step6_win;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static int wifi_scan_tick = 0;
static lv_timer_t* wifi_timer;
static lv_obj_t* wifi_list_cont;
static lv_obj_t* scanning_lbl;

static const char* wifi_ssid[] = {"ElseaHome_5G", "NETGEAR_EXT", "AndroidAP", "TP-Link_Office", "Guest_WiFi"};
static int wifi_bars[] = {4, 3, 3, 2, 1};
static int wifi_sec[] = {1, 1, 0, 1, 0};
static lv_obj_t* wifi_rows[5];
static int wifi_selected = -1;

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step6_win) lv_obj_add_flag(g_step6_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 7;
        extern void installer_show_step7(void);
        installer_show_step7();
    }
}

static void wifi_item_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_obj_t* obj = lv_event_get_target(e);
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        wifi_selected = idx;

        for (int i = 0; i < 5; i++) {
            if (!wifi_rows[i]) continue;
            if (i == idx) {
                lv_obj_set_style_border_color(wifi_rows[i], lv_color_hex(0x1E90FF), 0);
                lv_obj_set_style_border_width(wifi_rows[i], 2, 0);
                lv_obj_set_style_bg_color(wifi_rows[i], lv_color_hex(0x0A2040), 0);
            } else {
                lv_obj_set_style_border_color(wifi_rows[i], lv_color_hex(0x1E2A3E), 0);
                lv_obj_set_style_border_width(wifi_rows[i], 1, 0);
                lv_obj_set_style_bg_color(wifi_rows[i], lv_color_hex(0x0D1524), 0);
            }
        }
    }
}

static void add_wifi_item(int idx) {
    lv_obj_t* row = lv_obj_create(wifi_list_cont);
    wifi_rows[idx] = row;
    lv_obj_set_size(row, LV_PCT(100), 50);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x0D1524), 0);
    lv_obj_set_style_bg_opa(row, 255, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(0x1E2A3E), 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_radius(row, 8, 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, wifi_item_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)idx);

    // Wi-Fi Icon
    lv_obj_t* icon = lv_label_create(row);
    lv_label_set_text(icon, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_color(icon, lv_color_hex(0x1E90FF), 0);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 10, 0);

    // SSID
    lv_obj_t* lbl = lv_label_create(row);
    lv_label_set_text(lbl, wifi_ssid[idx]);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xEEF4FF), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_inter_500_16, 0);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 40, 0);

    // Security
    lv_obj_t* sec = lv_label_create(row);
    lv_label_set_text(sec, wifi_sec[idx] ? "Secured" : "Open");
    lv_obj_set_style_text_color(sec, wifi_sec[idx] ? lv_color_hex(0x888888) : lv_color_hex(0xE6A028), 0);
    lv_obj_set_style_text_font(sec, &lv_font_inter_400_16, 0);
    lv_obj_align(sec, LV_ALIGN_RIGHT_MID, -20, 0);
}

static void wifi_timer_cb(lv_timer_t* timer) {
    if (!g_step6_win || lv_obj_has_flag(g_step6_win, LV_OBJ_FLAG_HIDDEN)) return;

    if (wifi_scan_tick < 5) {
        add_wifi_item(wifi_scan_tick);
    } else if (wifi_scan_tick == 5) {
        lv_label_set_text(scanning_lbl, "Available Networks");
        lv_obj_set_style_text_color(scanning_lbl, lv_color_hex(0x5FC3FF), 0);
    }
    
    if (wifi_scan_tick < 10) wifi_scan_tick++;
}

void installer_show_step6(void) {
    if (g_step6_win) {
        lv_obj_clear_flag(g_step6_win, LV_OBJ_FLAG_HIDDEN);
        if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step6_win = lv_obj_create(scr);
    lv_obj_set_size(g_step6_win, 800, 640);
    lv_obj_center(g_step6_win);
    lv_obj_set_style_bg_color(g_step6_win, lv_color_hex(0x060D1C), 0);
    lv_obj_set_style_bg_grad_color(g_step6_win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(g_step6_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(g_step6_win, 0, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(g_step6_win);
    lv_label_set_text(title, "Network Connection");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t* sub = lv_label_create(g_step6_win);
    lv_label_set_text(sub, "Connect to a network for updates during installation.");
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(sub, &lv_font_inter_400_16, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 100);

    /* Main Container for Network */
    lv_obj_t* net_cont = lv_obj_create(g_step6_win);
    lv_obj_set_size(net_cont, 500, 360);
    lv_obj_align(net_cont, LV_ALIGN_TOP_MID, 0, 160);
    lv_obj_set_style_bg_color(net_cont, lv_color_hex(0x0D1524), 0);
    lv_obj_set_style_bg_opa(net_cont, 150, 0);
    lv_obj_set_style_border_color(net_cont, lv_color_hex(0x1E2A3E), 0);
    lv_obj_set_style_border_width(net_cont, 1, 0);
    lv_obj_set_style_radius(net_cont, 12, 0);

    /* Tab view for Wi-Fi / Ethernet */
    lv_obj_t* tabview = lv_tabview_create(net_cont, LV_DIR_TOP, 40);
    lv_obj_set_style_bg_color(tabview, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(tabview, 0, 0);

    lv_obj_t* btnm = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(btnm, lv_color_hex(0x0D1524), 0);
    lv_obj_set_style_text_color(btnm, lv_color_hex(0x6688AA), 0);
    lv_obj_set_style_text_color(btnm, lv_color_hex(0xFFFFFF), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(btnm, 0, 0);

    lv_obj_t* tab_wifi = lv_tabview_add_tab(tabview, "Wi-Fi");
    lv_obj_t* tab_eth = lv_tabview_add_tab(tabview, "Ethernet");

    /* Wi-Fi Tab Content */
    scanning_lbl = lv_label_create(tab_wifi);
    lv_label_set_text(scanning_lbl, "Scanning for networks...");
    lv_obj_set_style_text_color(scanning_lbl, lv_color_hex(0xE6A01E), 0);
    lv_obj_set_style_text_font(scanning_lbl, &lv_font_inter_500_16, 0);
    lv_obj_align(scanning_lbl, LV_ALIGN_TOP_LEFT, 10, 10);

    wifi_list_cont = lv_obj_create(tab_wifi);
    lv_obj_set_size(wifi_list_cont, LV_PCT(100), 230);
    lv_obj_align(wifi_list_cont, LV_ALIGN_TOP_MID, 0, 40);
    lv_obj_set_style_bg_opa(wifi_list_cont, 0, 0);
    lv_obj_set_style_border_width(wifi_list_cont, 0, 0);
    lv_obj_set_layout(wifi_list_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(wifi_list_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(wifi_list_cont, 8, 0);
    lv_obj_set_style_pad_all(wifi_list_cont, 0, 0);
    lv_obj_add_flag(wifi_list_cont, LV_OBJ_FLAG_SCROLLABLE);

    /* Ethernet Tab Content */
    lv_obj_t* eth_lbl = lv_label_create(tab_eth);
    lv_label_set_text(eth_lbl, LV_SYMBOL_OK " Ethernet cable detected");
    lv_obj_set_style_text_color(eth_lbl, lv_color_hex(0x2AC052), 0);
    lv_obj_set_style_text_font(eth_lbl, &lv_font_inter_500_16, 0);
    lv_obj_align(eth_lbl, LV_ALIGN_TOP_LEFT, 20, 20);

    lv_obj_t* eth_ip = lv_label_create(tab_eth);
    lv_label_set_text(eth_ip, "IP Address: 192.168.1.105 (DHCP)\nGateway: 192.168.1.1\nDNS: 8.8.8.8");
    lv_obj_set_style_text_color(eth_ip, lv_color_hex(0x949BAF), 0);
    lv_obj_align(eth_ip, LV_ALIGN_TOP_LEFT, 20, 50);

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(g_step6_win);
    lv_obj_set_size(btn_cont, 800, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    lv_obj_t* skip_cb = lv_checkbox_create(g_step6_win);
    lv_checkbox_set_text(skip_cb, "Skip network setup (not recommended)");
    lv_obj_set_style_text_color(skip_cb, lv_color_hex(0x888888), 0);
    lv_obj_align(skip_cb, LV_ALIGN_BOTTOM_LEFT, 40, -40);

    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 140, 40);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -40, 0);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x1E90FF), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0055FF), 0);
    lv_obj_set_style_shadow_width(cont_btn, 20, 0);
    lv_obj_set_style_radius(cont_btn, 20, 0);
    
    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Continue " LV_SYMBOL_RIGHT);
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);

    if (!wifi_timer) {
        wifi_timer = lv_timer_create(wifi_timer_cb, 300, NULL);
    }
    wifi_scan_tick = 0;
    for (int i=0;i<5;i++) wifi_rows[i] = NULL;
    wifi_selected = -1;
}
