#include "installer.h"
#include "installer_engine.h"
#include "pit.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

LV_FONT_DECLARE(lv_font_inter_700_48)
LV_FONT_DECLARE(lv_font_inter_600_16)
LV_FONT_DECLARE(lv_font_inter_500_16)
LV_FONT_DECLARE(lv_font_inter_400_16)

static lv_obj_t* g_step18_win = NULL;
static lv_obj_t* prg_bar = NULL;
static lv_obj_t* lbl_pct = NULL;
static lv_obj_t* lbl_stage = NULL;
static lv_obj_t* lbl_current_op = NULL;
static lv_obj_t* lbl_stats = NULL;
static lv_obj_t* log_ta = NULL;
static lv_obj_t* btn_finish = NULL;
static lv_obj_t* err_banner = NULL;
static lv_timer_t* engine_timer = NULL;
static installer_engine_t g_engine;
static int s_last_log_line = 0;

static void step18_cont_event_cb(lv_event_t* e) {
    (void)e;
    installer_state_t* st = installer_get_state();
    if (!st->install_success) return; /* Never advance if install did not succeed */
    installer_goto_step(19);
}

static void engine_tick_cb(lv_timer_t* timer) {
    installer_state_t* st = installer_get_state();
    uint32_t now_ticks = pit_get_ticks();
    st->install_elapsed_sec = (now_ticks - g_engine.start_tick) / 100;

    int res = installer_engine_step(&g_engine, st);

    /* Update Progress Bar & Percentage */
    int pct = (int)st->install_progress_pct;
    if (prg_bar) lv_bar_set_value(prg_bar, pct, LV_ANIM_OFF);
    if (lbl_pct) {
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
        lv_label_set_text(lbl_pct, pbuf);
    }

    /* Update Stage & Current Operation */
    if (lbl_stage) {
        char sbuf[96];
        snprintf(sbuf, sizeof(sbuf), "State: %s", installer_engine_state_name(g_engine.state));
        lv_label_set_text(lbl_stage, sbuf);
    }
    if (lbl_current_op) {
        lv_label_set_text(lbl_current_op, g_engine.current_op);
    }

    /* Drain all pending log lines */
    int total_logs = installer_logger_get_count();
    while (s_last_log_line < total_logs && log_ta) {
        char line_buf[128];
        if (installer_logger_get_line(s_last_log_line, line_buf, sizeof(line_buf)) == 0) {
            lv_textarea_add_text(log_ta, line_buf);
            lv_textarea_add_text(log_ta, "\n");
        }
        s_last_log_line++;
    }

    /* Update Stats: Elapsed time + MB written */
    if (lbl_stats) {
        uint32_t mm = st->install_elapsed_sec / 60;
        uint32_t ss = st->install_elapsed_sec % 60;
        uint32_t mb = g_engine.bytes_written / (1024 * 1024);
        uint32_t kb = (g_engine.bytes_written / 1024) % 1024;
        char stat_buf[80];
        snprintf(stat_buf, sizeof(stat_buf), "Elapsed: %02u:%02u  |  Written: %u.%02u MB  |  Files: %d",
                 mm, ss, mb, kb / 10, g_engine.files_written);
        lv_label_set_text(lbl_stats, stat_buf);
    }

    /* Finished or Error */
    if (res == 1) {
        /* Success */
        lv_timer_del(timer);
        engine_timer = NULL;
        st->install_in_progress = 0;
        st->install_finished = 1;
        st->install_success = 1;

        if (lbl_stage) {
            lv_label_set_text(lbl_stage, "Installation Completed Successfully!");
            lv_obj_set_style_text_color(lbl_stage, lv_color_hex(0x10B981), 0);
        }
        if (lbl_current_op) {
            lv_label_set_text(lbl_current_op, "All kernel, initrd, bootloader, and configuration sectors verified.");
        }
        if (prg_bar) {
            lv_bar_set_value(prg_bar, 100, LV_ANIM_OFF);
            lv_obj_set_style_bg_color(prg_bar, lv_color_hex(0x10B981), LV_PART_INDICATOR);
        }
        if (btn_finish) {
            lv_obj_clear_flag(btn_finish, LV_OBJ_FLAG_HIDDEN);
        }
    } else if (res == -1) {
        /* Error */
        lv_timer_del(timer);
        engine_timer = NULL;
        st->install_in_progress = 0;
        st->install_finished = 1;
        st->install_success = 0;

        if (err_banner) {
            char ebuf[160];
            snprintf(ebuf, sizeof(ebuf), "INSTALLATION FAILED: %s", g_engine.error_detail);
            lv_label_set_text(err_banner, ebuf);
            lv_obj_clear_flag(err_banner, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void installer_show_step18(void) {
    if (g_step18_win) {
        lv_obj_clear_flag(g_step18_win, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    g_step18_win = installer_create_base_screen(
        18,
        "Installing ELSEA OS",
        "Writing system files, partitioning storage, and configuring the boot environment."
    );

    installer_state_t* st = installer_get_state();
    st->install_in_progress = 1;
    st->install_finished = 0;
    st->install_success = 0;

    /* Initialize Engine State */
    installer_engine_init(&g_engine);
    s_last_log_line = 0;

    /* Header Progress Status Bar */
    lv_obj_t* status_cont = lv_obj_create(g_step18_win);
    lv_obj_set_size(status_cont, 720, 72);
    lv_obj_align(status_cont, LV_ALIGN_TOP_MID, 0, 130);
    lv_obj_set_style_bg_color(status_cont, lv_color_hex(0x0C1524), 0);
    lv_obj_set_style_border_color(status_cont, lv_color_hex(0x1B2C46), 0);
    lv_obj_set_style_border_width(status_cont, 1, 0);
    lv_obj_set_style_radius(status_cont, 10, 0);
    lv_obj_set_style_pad_all(status_cont, 8, 0);

    lbl_stage = lv_label_create(status_cont);
    lv_label_set_text(lbl_stage, "Stage 1 of 7: Initializing Installation Engine");
    lv_obj_set_style_text_font(lbl_stage, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(lbl_stage, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(lbl_stage, LV_ALIGN_TOP_LEFT, 6, 2);

    lbl_pct = lv_label_create(status_cont);
    lv_label_set_text(lbl_pct, "0%");
    lv_obj_set_style_text_font(lbl_pct, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(lbl_pct, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(lbl_pct, LV_ALIGN_TOP_RIGHT, -8, 2);

    /* Progress bar */
    prg_bar = lv_bar_create(status_cont);
    lv_obj_set_size(prg_bar, 700, 14);
    lv_obj_align(prg_bar, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_set_style_bg_color(prg_bar, lv_color_hex(0x162236), 0);
    lv_obj_set_style_bg_color(prg_bar, lv_color_hex(0x0088FF), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_color(prg_bar, lv_color_hex(0x0088FF), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_width(prg_bar, 15, LV_PART_INDICATOR);
    lv_bar_set_range(prg_bar, 0, 100);
    lv_bar_set_value(prg_bar, 0, LV_ANIM_OFF);

    lbl_current_op = lv_label_create(status_cont);
    lv_label_set_text(lbl_current_op, "Preparing storage partition...");
    lv_obj_set_style_text_font(lbl_current_op, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(lbl_current_op, lv_color_hex(0x8B9AB5), 0);
    lv_obj_align(lbl_current_op, LV_ALIGN_BOTTOM_LEFT, 6, -2);

    /* Real-Time Terminal Log Box */
    log_ta = lv_textarea_create(g_step18_win);
    lv_obj_set_size(log_ta, 720, 310);
    lv_obj_align(log_ta, LV_ALIGN_TOP_MID, 0, 210);
    lv_obj_set_style_bg_color(log_ta, lv_color_hex(0x060B14), 0);
    lv_obj_set_style_border_color(log_ta, lv_color_hex(0x16243A), 0);
    lv_obj_set_style_border_width(log_ta, 1, 0);
    lv_obj_set_style_radius(log_ta, 8, 0);
    lv_obj_set_style_text_font(log_ta, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(log_ta, lv_color_hex(0x86EFAC), 0); /* Terminal Green */
    lv_textarea_set_text(log_ta, "[INIT] Starting ElseaOS installation engine...\n");
    lv_textarea_set_cursor_click_pos(log_ta, false);

    /* Stats Banner */
    lbl_stats = lv_label_create(g_step18_win);
    lv_label_set_text(lbl_stats, "Elapsed: 00:00  |  Written: 0.0 MB  |  Files: 0");
    lv_obj_set_style_text_font(lbl_stats, &lv_font_inter_400_16, 0);
    lv_obj_set_style_text_color(lbl_stats, lv_color_hex(0x8B9AB5), 0);
    lv_obj_align(lbl_stats, LV_ALIGN_TOP_MID, 0, 528);

    /* Error Banner (hidden by default) */
    err_banner = lv_label_create(g_step18_win);
    lv_label_set_text(err_banner, "");
    lv_obj_set_style_text_font(err_banner, &lv_font_inter_600_16, 0);
    lv_obj_set_style_text_color(err_banner, lv_color_hex(0xEF4444), 0);
    lv_obj_align(err_banner, LV_ALIGN_TOP_MID, 0, 550);
    lv_obj_add_flag(err_banner, LV_OBJ_FLAG_HIDDEN);

    /* Bottom Navigation / Finish Button */
    lv_obj_t* btn_cont = lv_obj_create(g_step18_win);
    lv_obj_set_size(btn_cont, 800, 60);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_opa(btn_cont, 0, 0);
    lv_obj_set_style_border_width(btn_cont, 0, 0);

    btn_finish = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_finish, 200, 42);
    lv_obj_align(btn_finish, LV_ALIGN_RIGHT_MID, -40, 0);
    lv_obj_set_style_bg_color(btn_finish, lv_color_hex(0x10B981), 0);
    lv_obj_set_style_shadow_color(btn_finish, lv_color_hex(0x059669), 0);
    lv_obj_set_style_shadow_width(btn_finish, 20, 0);
    lv_obj_set_style_radius(btn_finish, 21, 0);
    lv_obj_add_event_cb(btn_finish, step18_cont_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(btn_finish, LV_OBJ_FLAG_HIDDEN); /* Hidden until installation verified */

    lv_obj_t* fin_lbl = lv_label_create(btn_finish);
    lv_label_set_text(fin_lbl, "Next: First Boot " LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(fin_lbl, &lv_font_inter_600_16, 0);
    lv_obj_center(fin_lbl);

    /* Launch non-blocking installation worker timer */
    engine_timer = lv_timer_create(engine_tick_cb, 45, NULL);
}

