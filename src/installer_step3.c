#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>

extern void* g_installer_win;
static lv_obj_t* g_step3_win;
static lv_obj_t* tz_dropdown;
static lv_obj_t* pin_dot;
static lv_obj_t* pin_halo;
static lv_obj_t* pin_lbl;
static lv_obj_t* time_lbl;
static lv_obj_t* date_lbl;
static lv_timer_t* rtc_timer;

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

extern void bmp_load_to_buffer_scaled(const char*, uint32_t*, int, int, int, int, int, int);

static void continue_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step3_win) lv_obj_add_flag(g_step3_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 4;
        extern void installer_show_step4(void);
        installer_show_step4();
    }
}

struct rtc_time {
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint16_t year;
};
extern void rtc_read(struct rtc_time* t);

static void tz_timer_cb(lv_timer_t* timer) {
    if (!g_step3_win || lv_obj_has_flag(g_step3_win, LV_OBJ_FLAG_HIDDEN)) return;
    struct rtc_time t;
    rtc_read(&t);
    
    char tbuf[64];
    extern int sprintf(char*, const char*, ...);
    int h = t.hour % 12;
    if (h == 0) h = 12;
    sprintf(tbuf, "Current Time: #FFFFFF %02d:%02d:%02d %s#", h, t.minute, t.second, t.hour >= 12 ? "PM" : "AM");
    lv_label_set_text(time_lbl, tbuf);

    char dbuf[64];
    sprintf(dbuf, "Current Date: #FFFFFF %02d/%02d/%04d#", t.month, t.day, t.year);
    lv_label_set_text(date_lbl, dbuf);
}

static void tz_dropdown_event_cb(lv_event_t* e) {
    int idx = lv_dropdown_get_selected(tz_dropdown);
    int px = 110, py = 100;
    const char* pname = "San Francisco";
    if (idx == 0) { px = 110; py = 100; pname = "San Francisco"; }
    else if (idx == 1) { px = 160; py = 95; pname = "New York"; }
    else if (idx == 2) { px = 280; py = 75; pname = "London"; }
    else if (idx == 3) { px = 500; py = 95; pname = "Tokyo"; }

    lv_obj_set_pos(pin_dot, px, py);
    lv_obj_set_pos(pin_halo, px - 14, py - 14);
    lv_obj_set_pos(pin_lbl, px + 20, py - 5);
    lv_label_set_text(pin_lbl, pname);
}

static void back_btn_event_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (g_step3_win) lv_obj_add_flag(g_step3_win, LV_OBJ_FLAG_HIDDEN);
        extern int current_step;
        current_step = 2;
        extern void installer_show_step2(void);
        installer_show_step2();
    }
}

void installer_show_step3(void) {
    if (g_step3_win) {
        lv_obj_clear_flag(g_step3_win, LV_OBJ_FLAG_HIDDEN);
        if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (g_installer_win) lv_obj_add_flag((lv_obj_t*)g_installer_win, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* scr = lv_disp_get_scr_act(NULL);
    g_step3_win = lv_obj_create(scr);
    lv_obj_set_size(g_step3_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_step3_win, lv_color_hex(0x06111a), 0); // dark map bg
    lv_obj_set_style_bg_grad_color(g_step3_win, lv_color_hex(0x020508), 0);
    lv_obj_set_style_bg_grad_dir(g_step3_win, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(g_step3_win, 255, 0);
    lv_obj_set_style_border_width(g_step3_win, 0, 0);
    lv_obj_set_style_radius(g_step3_win, 0, 0);

    /* Floating glass container */
    lv_obj_t* main_cont = lv_obj_create(g_step3_win);
    lv_obj_set_size(main_cont, 860, 560);
    lv_obj_center(main_cont);
    lv_obj_set_style_bg_color(main_cont, lv_color_hex(0x181818), 0);
    lv_obj_set_style_bg_opa(main_cont, 150, 0); // frosted glass
    lv_obj_set_style_border_width(main_cont, 1, 0);
    lv_obj_set_style_border_color(main_cont, lv_color_hex(0x334455), 0);
    lv_obj_set_style_radius(main_cont, 16, 0);
    lv_obj_set_style_shadow_color(main_cont, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_width(main_cont, 80, 0);
    lv_obj_set_style_shadow_opa(main_cont, 150, 0);

    /* Title */
    lv_obj_t* title = lv_label_create(main_cont);
    lv_label_set_text(title, "Select Your Time Zone");
    lv_obj_set_style_text_font(title, &lv_font_inter_700_48, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);

    /* World Map */
    static lv_img_dsc_t map_img_dsc;
    map_img_dsc.header.always_zero = 0;
    map_img_dsc.header.w = 700;
    map_img_dsc.header.h = 350;
    map_img_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    static uint32_t map_buf[700*350];
    bmp_load_to_buffer_scaled("worldmap_glow.bmp", map_buf, 700, 350, 0, 0, 700, 350);
    map_img_dsc.data = (const uint8_t*)map_buf;
    map_img_dsc.data_size = 700 * 350 * 4;

    lv_obj_t* img_map = lv_img_create(main_cont);
    lv_img_set_src(img_map, &map_img_dsc);
    lv_obj_align(img_map, LV_ALIGN_TOP_MID, 0, 70);

    /* Pin overlay (San Francisco) */
    pin_dot = lv_obj_create(img_map);
    lv_obj_set_size(pin_dot, 14, 14);
    lv_obj_set_style_radius(pin_dot, 7, 0);
    lv_obj_set_style_bg_color(pin_dot, lv_color_hex(0xffcc00), 0);
    lv_obj_set_style_border_width(pin_dot, 0, 0);
    lv_obj_set_style_shadow_color(pin_dot, lv_color_hex(0xffcc00), 0);
    lv_obj_set_style_shadow_width(pin_dot, 20, 0);
    lv_obj_set_style_shadow_spread(pin_dot, 2, 0);
    lv_obj_set_pos(pin_dot, 110, 100);

    pin_halo = lv_obj_create(img_map);
    lv_obj_set_size(pin_halo, 50, 50);
    lv_obj_set_style_radius(pin_halo, 25, 0);
    lv_obj_set_style_bg_opa(pin_halo, 0, 0);
    lv_obj_set_style_border_width(pin_halo, 2, 0);
    lv_obj_set_style_border_color(pin_halo, lv_color_hex(0xffcc00), 0);
    lv_obj_set_style_border_opa(pin_halo, 100, 0);
    lv_obj_set_style_shadow_color(pin_halo, lv_color_hex(0xffcc00), 0);
    lv_obj_set_style_shadow_width(pin_halo, 30, 0);
    lv_obj_set_pos(pin_halo, 92, 82);

    pin_lbl = lv_label_create(img_map);
    lv_label_set_text(pin_lbl, "San Francisco");
    lv_obj_set_style_text_color(pin_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(pin_lbl, &lv_font_inter_500_16, 0);
    lv_obj_set_style_bg_color(pin_lbl, lv_color_hex(0x222222), 0);
    lv_obj_set_style_bg_opa(pin_lbl, 200, 0);
    lv_obj_set_style_pad_all(pin_lbl, 4, 0);
    lv_obj_set_style_radius(pin_lbl, 4, 0);
    lv_obj_set_pos(pin_lbl, 130, 95);

    /* Timezone Dropdown */
    lv_obj_t* tz_lbl = lv_label_create(main_cont);
    lv_label_set_text(tz_lbl, "Your Time Zone:");
    lv_obj_set_style_text_color(tz_lbl, lv_color_hex(0xAAAAAA), 0);
    lv_obj_set_style_text_font(tz_lbl, &lv_font_inter_500_16, 0);
    lv_obj_align(tz_lbl, LV_ALIGN_BOTTOM_MID, 0, -110);

    tz_dropdown = lv_dropdown_create(main_cont);
    lv_dropdown_set_options(tz_dropdown, "America/Los_Angeles - Pacific Time (PST, UTC-8:00)\n"
                                         "America/New_York - Eastern Time (EST, UTC-5:00)\n"
                                         "Europe/London - Greenwich Mean Time (GMT, UTC+0:00)\n"
                                         "Asia/Tokyo - Japan Standard Time (JST, UTC+9:00)");
    lv_obj_set_size(tz_dropdown, 450, 40);
    lv_obj_align(tz_dropdown, LV_ALIGN_BOTTOM_MID, 0, -65);
    lv_obj_set_style_bg_color(tz_dropdown, lv_color_hex(0x1E2430), 0);
    lv_obj_set_style_bg_opa(tz_dropdown, 180, 0);
    lv_obj_set_style_text_color(tz_dropdown, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(tz_dropdown, 1, 0);
    lv_obj_set_style_border_color(tz_dropdown, lv_color_hex(0x446688), 0);
    lv_obj_set_style_radius(tz_dropdown, 8, 0);
    lv_obj_add_event_cb(tz_dropdown, tz_dropdown_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    /* Current Time & Date Labels */
    time_lbl = lv_label_create(main_cont);
    lv_label_set_text(time_lbl, "Current Time: #FFFFFF 11:34 AM (PST)#");
    lv_label_set_recolor(time_lbl, 1);
    lv_obj_set_style_text_color(time_lbl, lv_color_hex(0x888888), 0);
    lv_obj_align(time_lbl, LV_ALIGN_BOTTOM_MID, -140, -25);

    date_lbl = lv_label_create(main_cont);
    lv_label_set_text(date_lbl, "Current Date: #FFFFFF October 26, 2023#");
    lv_label_set_recolor(date_lbl, 1);
    lv_obj_set_style_text_color(date_lbl, lv_color_hex(0x888888), 0);
    lv_obj_align(date_lbl, LV_ALIGN_BOTTOM_MID, 140, -25);

    if (!rtc_timer) {
        rtc_timer = lv_timer_create(tz_timer_cb, 1000, NULL);
    }

    /* Bottom Buttons */
    lv_obj_t* btn_cont = lv_obj_create(main_cont);
    lv_obj_set_size(btn_cont, 860, 70);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, 10);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    /* Back Button */
    lv_obj_t* back_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(back_btn, 100, 44);
    lv_obj_align(back_btn, LV_ALIGN_RIGHT_MID, -180, 0);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(back_btn, 22, 0);
    lv_obj_t* back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, "Back");
    lv_obj_center(back_lbl);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);

    /* Continue Button */
    lv_obj_t* cont_btn = lv_btn_create(btn_cont);
    lv_obj_set_size(cont_btn, 130, 44);
    lv_obj_align(cont_btn, LV_ALIGN_RIGHT_MID, -30, 0);
    lv_obj_set_style_bg_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_color(cont_btn, lv_color_hex(0x0088ff), 0);
    lv_obj_set_style_shadow_width(cont_btn, 30, 0);
    lv_obj_set_style_shadow_spread(cont_btn, 3, 0);
    lv_obj_set_style_shadow_opa(cont_btn, 140, 0);
    lv_obj_set_style_radius(cont_btn, 22, 0);
    lv_obj_t* cont_lbl = lv_label_create(cont_btn);
    lv_label_set_text(cont_lbl, "Continue");
    lv_obj_center(cont_lbl);
    lv_obj_add_event_cb(cont_btn, continue_btn_event_cb, LV_EVENT_CLICKED, NULL);
}
