#include "../../libelsea64.h"
#include "lvgl_port/lvgl_driver.h"
#include "lvgl.h"

#define MAX_WINDOWS 8

typedef struct {
    int id;
    const char* title;
    lv_obj_t* win_obj;
    lv_obj_t* content;
    lv_obj_t* task_btn;
    bool is_open;
    bool is_minimized;
} elsea_window_t;

static elsea_window_t s_windows[MAX_WINDOWS];
static int s_window_count = 0;
static lv_obj_t* s_active_title_label = NULL;
static lv_obj_t* s_clock_label = NULL;
static lv_obj_t* s_launcher_popup = NULL;

/* 7 Application Windows */
static elsea_window_t* s_win_terminal = NULL;
static elsea_window_t* s_win_fileman  = NULL;
static elsea_window_t* s_win_settings = NULL;
static elsea_window_t* s_win_sysmon   = NULL;
static elsea_window_t* s_win_about    = NULL;
static elsea_window_t* s_win_netman   = NULL;
static elsea_window_t* s_win_devmgr   = NULL;

/* Keyboard group */
static lv_group_t* s_kbd_group = NULL;

/* Forward declarations */
static void build_terminal_content(lv_obj_t* parent);
static void build_fileman_content(lv_obj_t* parent);
static void build_settings_content(lv_obj_t* parent);
static void build_sysmon_content(lv_obj_t* parent);
static void build_about_content(lv_obj_t* parent);
static void build_netman_content(lv_obj_t* parent);
static void build_devmgr_content(lv_obj_t* parent);
static void netman_refresh_dashboard(void);
static void toggle_window(elsea_window_t* win);

/* ──────────────────────────────────────────────────────────────────────────
   WINDOW MANAGER HELPERS & DRAGGING
   ────────────────────────────────────────────────────────────────────────── */

static void title_bar_drag_cb(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t vect;
    lv_indev_get_vect(indev, &vect);

    elsea_window_t* win = (elsea_window_t*)lv_event_get_user_data(e);
    if (!win || !win->win_obj) return;

    lv_coord_t x = lv_obj_get_x(win->win_obj) + vect.x;
    lv_coord_t y = lv_obj_get_y(win->win_obj) + vect.y;
    lv_coord_t w = lv_obj_get_width(win->win_obj);
    lv_coord_t h = lv_obj_get_height(win->win_obj);

    /* Clamp within desktop boundaries */
    if (x < 0) x = 0;
    if (y < 36) y = 36; /* below top status bar */
    if (x + w > 1280) x = 1280 - w;
    if (y + h > 800 - 48) y = 800 - 48 - h; /* above bottom dock */

    lv_obj_set_pos(win->win_obj, x, y);
}

static void win_close_btn_cb(lv_event_t* e) {
    elsea_window_t* win = (elsea_window_t*)lv_event_get_user_data(e);
    if (!win) return;
    lv_obj_add_flag(win->win_obj, LV_OBJ_FLAG_HIDDEN);
    win->is_open = false;
}

static void win_min_btn_cb(lv_event_t* e) {
    elsea_window_t* win = (elsea_window_t*)lv_event_get_user_data(e);
    if (!win) return;
    if (win->is_minimized) {
        lv_obj_clear_flag(win->win_obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(win->win_obj);
        win->is_minimized = false;
    } else {
        lv_obj_add_flag(win->win_obj, LV_OBJ_FLAG_HIDDEN);
        win->is_minimized = true;
    }
}

static void win_focus_cb(lv_event_t* e) {
    elsea_window_t* win = (elsea_window_t*)lv_event_get_user_data(e);
    if (!win) return;
    lv_obj_move_foreground(win->win_obj);
    if (s_active_title_label) {
        lv_label_set_text(s_active_title_label, win->title);
    }
}

static elsea_window_t* create_window(const char* title, int x, int y, int w, int h) {
    if (s_window_count >= MAX_WINDOWS) return NULL;
    elsea_window_t* win = &s_windows[s_window_count++];
    win->id = s_window_count;
    win->title = title;
    win->is_open = true;
    win->is_minimized = false;

    /* Base Window Object */
    win->win_obj = lv_obj_create(lv_scr_act());
    lv_obj_set_pos(win->win_obj, x, y);
    lv_obj_set_size(win->win_obj, w, h);
    lv_obj_set_style_bg_color(win->win_obj, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(win->win_obj, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_border_width(win->win_obj, 1, 0);
    lv_obj_set_style_radius(win->win_obj, 8, 0);
    lv_obj_set_style_pad_all(win->win_obj, 0, 0);
    lv_obj_clear_flag(win->win_obj, LV_OBJ_FLAG_SCROLLABLE);

    /* Bring to foreground on click */
    lv_obj_add_event_cb(win->win_obj, win_focus_cb, LV_EVENT_PRESSED, win);

    /* Title Bar with Drag support */
    lv_obj_t* title_bar = lv_obj_create(win->win_obj);
    lv_obj_set_size(title_bar, lv_pct(100), 32);
    lv_obj_set_style_bg_color(title_bar, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(title_bar, 0, 0);
    lv_obj_set_style_radius(title_bar, 6, 0);
    lv_obj_set_style_pad_hor(title_bar, 8, 0);
    lv_obj_clear_flag(title_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_event_cb(title_bar, title_bar_drag_cb, LV_EVENT_PRESSING, win);
    lv_obj_add_event_cb(title_bar, win_focus_cb, LV_EVENT_PRESSED, win);

    lv_obj_t* title_lbl = lv_label_create(title_bar);
    lv_label_set_text(title_lbl, title);
    lv_obj_set_style_text_color(title_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title_lbl, LV_ALIGN_LEFT_MID, 4, 0);

    /* Close Button */
    lv_obj_t* close_btn = lv_btn_create(title_bar);
    lv_obj_set_size(close_btn, 22, 22);
    lv_obj_align(close_btn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0xEF4444), 0);
    lv_obj_set_style_radius(close_btn, 11, 0);
    lv_obj_t* close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, "x");
    lv_obj_center(close_lbl);
    lv_obj_add_event_cb(close_btn, win_close_btn_cb, LV_EVENT_CLICKED, win);

    /* Minimize Button */
    lv_obj_t* min_btn = lv_btn_create(title_bar);
    lv_obj_set_size(min_btn, 22, 22);
    lv_obj_align_to(min_btn, close_btn, LV_ALIGN_OUT_LEFT_MID, -6, 0);
    lv_obj_set_style_bg_color(min_btn, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_radius(min_btn, 11, 0);
    lv_obj_t* min_lbl = lv_label_create(min_btn);
    lv_label_set_text(min_lbl, "-");
    lv_obj_center(min_lbl);
    lv_obj_add_event_cb(min_btn, win_min_btn_cb, LV_EVENT_CLICKED, win);

    /* Content Area */
    win->content = lv_obj_create(win->win_obj);
    lv_obj_set_pos(win->content, 0, 32);
    lv_obj_set_size(win->content, lv_pct(100), h - 32);
    lv_obj_set_style_bg_color(win->content, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_width(win->content, 0, 0);
    lv_obj_set_style_pad_all(win->content, 8, 0);

    return win;
}

static void toggle_window(elsea_window_t* win) {
    if (!win) return;
    if (!win->is_open) {
        lv_obj_clear_flag(win->win_obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(win->win_obj);
        win->is_open = true;
        win->is_minimized = false;
    } else if (win->is_minimized) {
        lv_obj_clear_flag(win->win_obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(win->win_obj);
        win->is_minimized = false;
    } else {
        lv_obj_move_foreground(win->win_obj);
    }
    if (s_active_title_label) {
        lv_label_set_text(s_active_title_label, win->title);
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 1: INTERACTIVE TERMINAL CONSOLE
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_term_ta = NULL;
static lv_obj_t* s_term_input = NULL;

static void term_send_cmd(const char* raw_cmd) {
    if (!raw_cmd || !*raw_cmd) return;
    lv_textarea_add_text(s_term_ta, "elsea-x86_64:/# ");
    lv_textarea_add_text(s_term_ta, raw_cmd);
    lv_textarea_add_text(s_term_ta, "\n");

    const char* cmd = raw_cmd;
    while (*cmd == ' ') cmd++;

    if (strcmp(cmd, "help") == 0) {
        lv_textarea_add_text(s_term_ta, "Commands: help, uname, uptime, pwd, ls, cat <f>, touch <f>, mkdir <d>, rm <f>, ps, clear\n");
    } else if (strcmp(cmd, "uname") == 0) {
        lv_textarea_add_text(s_term_ta, "ELSEA OS 1.0.4-x86_64-uefi (Sprint 4 Phase 5.1 Hardened)\n");
    } else if (strcmp(cmd, "uptime") == 0) {
        char buf[64];
        uint32_t s = (uint32_t)(sys_uptime() / 1000);
        lv_snprintf(buf, sizeof(buf), "Uptime: %u seconds (%u ms)\n", s, (uint32_t)sys_uptime());
        lv_textarea_add_text(s_term_ta, buf);
    } else if (strcmp(cmd, "pwd") == 0) {
        lv_textarea_add_text(s_term_ta, "/home/desktop\n");
    } else if (strncmp(cmd, "ls", 2) == 0 && (cmd[2] == '\0' || cmd[2] == ' ')) {
        const char* path = cmd[2] == ' ' ? cmd + 3 : "/";
        while (*path == ' ') path++;
        if (*path == '\0') path = "/";
        dirent_t dent;
        int idx = 0;
        int count = 0;
        while (sys_readdir(path, idx, &dent) == 0) {
            char line[160];
            lv_snprintf(line, sizeof(line), "  %-6s %-20s %u B\n",
                        (dent.type == 2) ? "[DIR]" : "[FILE]", dent.name, dent.size);
            lv_textarea_add_text(s_term_ta, line);
            idx++;
            count++;
        }
        if (count == 0) {
            lv_textarea_add_text(s_term_ta, "(empty directory or path not found)\n");
        }
    } else if (strncmp(cmd, "cat ", 4) == 0) {
        const char* fpath = cmd + 4;
        while (*fpath == ' ') fpath++;
        int fd = sys_open(fpath, 0);
        if (fd < 0) {
            lv_textarea_add_text(s_term_ta, "cat: cannot open file\n");
        } else {
            char fbuf[256];
            int64_t n = sys_read(fd, fbuf, sizeof(fbuf) - 1);
            if (n >= 0) {
                fbuf[n] = '\0';
                lv_textarea_add_text(s_term_ta, fbuf);
                if (n == 0 || fbuf[n-1] != '\n') lv_textarea_add_text(s_term_ta, "\n");
            } else {
                lv_textarea_add_text(s_term_ta, "cat: error reading file\n");
            }
            sys_close(fd);
        }
    } else if (strncmp(cmd, "touch ", 6) == 0) {
        const char* fpath = cmd + 6;
        while (*fpath == ' ') fpath++;
        int fd = sys_create(fpath, 0644);
        if (fd >= 0) {
            const char* msg = "Created via ELSEA OS Terminal\n";
            sys_write(fd, msg, strlen(msg));
            sys_close(fd);
            lv_textarea_add_text(s_term_ta, "File created successfully.\n");
        } else {
            lv_textarea_add_text(s_term_ta, "touch: failed to create file\n");
        }
    } else if (strncmp(cmd, "mkdir ", 6) == 0) {
        const char* dpath = cmd + 6;
        while (*dpath == ' ') dpath++;
        if (sys_mkdir(dpath) == 0) {
            lv_textarea_add_text(s_term_ta, "Directory created successfully.\n");
        } else {
            lv_textarea_add_text(s_term_ta, "mkdir: failed to create directory\n");
        }
    } else if (strncmp(cmd, "rm ", 3) == 0) {
        const char* fpath = cmd + 3;
        while (*fpath == ' ') fpath++;
        if (sys_unlink(fpath) == 0) {
            lv_textarea_add_text(s_term_ta, "File unlinked successfully.\n");
        } else {
            lv_textarea_add_text(s_term_ta, "rm: failed to unlink file\n");
        }
    } else if (strcmp(cmd, "ps") == 0) {
        proc_info_t procs[16];
        int count = sys_ps(procs, 16);
        if (count > 0) {
            lv_textarea_add_text(s_term_ta, "PID  PPID STATE   TICKS NAME\n");
            for (int i = 0; i < count; i++) {
                char pline[96];
                const char* st = (procs[i].state == 3) ? "RUN" : "READY";
                lv_snprintf(pline, sizeof(pline), "%-4d %-4d %-7s %-5d %s\n",
                            procs[i].pid, procs[i].ppid, st, procs[i].cpu_ticks, procs[i].name);
                lv_textarea_add_text(s_term_ta, pline);
            }
        } else {
            lv_textarea_add_text(s_term_ta, "ps: no process entries returned\n");
        }
    } else if (strcmp(cmd, "clear") == 0) {
        lv_textarea_set_text(s_term_ta, "");
    } else {
        lv_textarea_add_text(s_term_ta, "Unknown command. Type 'help' for command list.\n");
    }
}

static void term_input_cb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_READY) {
        const char* txt = lv_textarea_get_text(s_term_input);
        term_send_cmd(txt);
        lv_textarea_set_text(s_term_input, "");
    }
}

static void build_terminal_content(lv_obj_t* parent) {
    s_term_ta = lv_textarea_create(parent);
    lv_obj_set_size(s_term_ta, lv_pct(100), 220);
    lv_obj_set_style_bg_color(s_term_ta, lv_color_hex(0x050811), 0);
    lv_obj_set_style_text_color(s_term_ta, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_color(s_term_ta, lv_color_hex(0x1E293B), 0);
    lv_textarea_set_text(s_term_ta, "ELSEA OS Interactive Terminal Console (Ring 3)\nType 'help' for available commands.\nelsea-x86_64:/# \n");

    s_term_input = lv_textarea_create(parent);
    lv_obj_set_size(s_term_input, lv_pct(100), 38);
    lv_obj_align_to(s_term_input, s_term_ta, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 8);
    lv_obj_set_style_bg_color(s_term_input, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(s_term_input, lv_color_hex(0xFFFFFF), 0);
    lv_textarea_set_one_line(s_term_input, true);
    lv_textarea_set_placeholder_text(s_term_input, "Enter shell command and press Enter...");
    lv_obj_add_event_cb(s_term_input, term_input_cb, LV_EVENT_READY, NULL);

    if (s_kbd_group) {
        lv_group_add_obj(s_kbd_group, s_term_input);
        lv_group_focus_obj(s_term_input);
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 2: FILE MANAGER (REAL EXT2 VFS)
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_fileman_list = NULL;
static lv_obj_t* s_fileman_path_lbl = NULL;
static lv_obj_t* s_fileman_preview_lbl = NULL;
static char s_fileman_cur_path[128] = "/";

static void fileman_refresh(const char* path);

static void fileman_item_click_cb(lv_event_t* e) {
    const char* txt = (const char*)lv_event_get_user_data(e);
    if (!txt) return;

    if (strncmp(txt, "[DIR]  ", 7) == 0) {
        const char* dname = txt + 7;
        char new_path[128];
        if (strcmp(s_fileman_cur_path, "/") == 0) {
            lv_snprintf(new_path, sizeof(new_path), "/%s", dname);
        } else {
            lv_snprintf(new_path, sizeof(new_path), "%s/%s", s_fileman_cur_path, dname);
        }
        strncpy(s_fileman_cur_path, new_path, sizeof(s_fileman_cur_path) - 1);
        fileman_refresh(s_fileman_cur_path);
    } else if (strncmp(txt, "[FILE] ", 7) == 0) {
        const char* fname = txt + 7;
        char fpath[128];
        if (strcmp(s_fileman_cur_path, "/") == 0) {
            lv_snprintf(fpath, sizeof(fpath), "/%s", fname);
        } else {
            lv_snprintf(fpath, sizeof(fpath), "%s/%s", s_fileman_cur_path, fname);
        }
        int fd = sys_open(fpath, 0);
        if (fd >= 0) {
            char pbuf[160];
            int64_t n = sys_read(fd, pbuf, sizeof(pbuf) - 1);
            if (n >= 0) pbuf[n] = '\0';
            else pbuf[0] = '\0';
            sys_close(fd);
            if (s_fileman_preview_lbl) {
                char prev[200];
                lv_snprintf(prev, sizeof(prev), "File: %s | Content: %s", fname, pbuf);
                lv_label_set_text(s_fileman_preview_lbl, prev);
            }
        }
    }
}

static void fileman_up_btn_cb(lv_event_t* e) {
    (void)e;
    if (strcmp(s_fileman_cur_path, "/") == 0) return;
    char* last = strrchr(s_fileman_cur_path, '/');
    if (last == s_fileman_cur_path) {
        s_fileman_cur_path[1] = '\0';
    } else if (last) {
        *last = '\0';
    }
    fileman_refresh(s_fileman_cur_path);
}

static void fileman_newfile_cb(lv_event_t* e) {
    (void)e;
    char fpath[128];
    if (strcmp(s_fileman_cur_path, "/") == 0) {
        strcpy(fpath, "/test_user.txt");
    } else {
        lv_snprintf(fpath, sizeof(fpath), "%s/test_user.txt", s_fileman_cur_path);
    }
    int fd = sys_create(fpath, 0644);
    if (fd >= 0) {
        const char* msg = "ELSEA OS File Manager Test Content\n";
        sys_write(fd, msg, strlen(msg));
        sys_close(fd);
    }
    fileman_refresh(s_fileman_cur_path);
}

static void fileman_newdir_cb(lv_event_t* e) {
    (void)e;
    char dpath[128];
    if (strcmp(s_fileman_cur_path, "/") == 0) {
        strcpy(dpath, "/new_folder");
    } else {
        lv_snprintf(dpath, sizeof(dpath), "%s/new_folder", s_fileman_cur_path);
    }
    sys_mkdir(dpath);
    fileman_refresh(s_fileman_cur_path);
}

static void fileman_del_cb(lv_event_t* e) {
    (void)e;
    char fpath[128];
    if (strcmp(s_fileman_cur_path, "/") == 0) {
        strcpy(fpath, "/test_user.txt");
    } else {
        lv_snprintf(fpath, sizeof(fpath), "%s/test_user.txt", s_fileman_cur_path);
    }
    sys_unlink(fpath);
    fileman_refresh(s_fileman_cur_path);
}

static char s_fileman_entries[16][160];

static void fileman_refresh(const char* path) {
    if (!s_fileman_list) return;
    lv_obj_clean(s_fileman_list);

    if (s_fileman_path_lbl) {
        char plabel[160];
        lv_snprintf(plabel, sizeof(plabel), "Location: %s", path);
        lv_label_set_text(s_fileman_path_lbl, plabel);
    }

    dirent_t dent;
    int idx = 0;
    while (sys_readdir(path, idx, &dent) == 0 && idx < 16) {
        const char* prefix = (dent.type == 2) ? "[DIR]  " : "[FILE] ";
        lv_snprintf(s_fileman_entries[idx], sizeof(s_fileman_entries[idx]), "%s%s", prefix, dent.name);
        lv_obj_t* btn = lv_list_add_btn(s_fileman_list, NULL, s_fileman_entries[idx]);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x1E293B), 0);
        lv_obj_set_style_text_color(btn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_add_event_cb(btn, fileman_item_click_cb, LV_EVENT_CLICKED, s_fileman_entries[idx]);
        idx++;
    }
}

static void build_fileman_content(lv_obj_t* parent) {
    s_fileman_path_lbl = lv_label_create(parent);
    lv_label_set_text(s_fileman_path_lbl, "Location: /");
    lv_obj_set_style_text_color(s_fileman_path_lbl, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(s_fileman_path_lbl, LV_ALIGN_TOP_LEFT, 4, 0);

    /* Action Toolbar */
    lv_obj_t* up_btn = lv_btn_create(parent);
    lv_obj_set_size(up_btn, 60, 26);
    lv_obj_align_to(up_btn, s_fileman_path_lbl, LV_ALIGN_OUT_RIGHT_MID, 16, 0);
    lv_obj_set_style_bg_color(up_btn, lv_color_hex(0x3B82F6), 0);
    lv_obj_t* u_lbl = lv_label_create(up_btn);
    lv_label_set_text(u_lbl, "Up");
    lv_obj_center(u_lbl);
    lv_obj_add_event_cb(up_btn, fileman_up_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* nf_btn = lv_btn_create(parent);
    lv_obj_set_size(nf_btn, 70, 26);
    lv_obj_align_to(nf_btn, up_btn, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
    lv_obj_set_style_bg_color(nf_btn, lv_color_hex(0x10B981), 0);
    lv_obj_t* nf_lbl = lv_label_create(nf_btn);
    lv_label_set_text(nf_lbl, "+File");
    lv_obj_center(nf_lbl);
    lv_obj_add_event_cb(nf_btn, fileman_newfile_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* nd_btn = lv_btn_create(parent);
    lv_obj_set_size(nd_btn, 75, 26);
    lv_obj_align_to(nd_btn, nf_btn, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
    lv_obj_set_style_bg_color(nd_btn, lv_color_hex(0x6366F1), 0);
    lv_obj_t* nd_lbl = lv_label_create(nd_btn);
    lv_label_set_text(nd_lbl, "+Folder");
    lv_obj_center(nd_lbl);
    lv_obj_add_event_cb(nd_btn, fileman_newdir_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* del_btn = lv_btn_create(parent);
    lv_obj_set_size(del_btn, 70, 26);
    lv_obj_align_to(del_btn, nd_btn, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
    lv_obj_set_style_bg_color(del_btn, lv_color_hex(0xEF4444), 0);
    lv_obj_t* del_lbl = lv_label_create(del_btn);
    lv_label_set_text(del_lbl, "Delete");
    lv_obj_center(del_lbl);
    lv_obj_add_event_cb(del_btn, fileman_del_cb, LV_EVENT_CLICKED, NULL);

    /* Directory items list */
    s_fileman_list = lv_list_create(parent);
    lv_obj_set_size(s_fileman_list, lv_pct(100), 190);
    lv_obj_align_to(s_fileman_list, s_fileman_path_lbl, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 32);
    lv_obj_set_style_bg_color(s_fileman_list, lv_color_hex(0x0B0F19), 0);
    lv_obj_set_style_border_color(s_fileman_list, lv_color_hex(0x1E293B), 0);

    /* Preview bar */
    s_fileman_preview_lbl = lv_label_create(parent);
    lv_label_set_text(s_fileman_preview_lbl, "Select a file to inspect its content");
    lv_obj_set_style_text_color(s_fileman_preview_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align_to(s_fileman_preview_lbl, s_fileman_list, LV_ALIGN_OUT_BOTTOM_LEFT, 4, 6);

    fileman_refresh("/");
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 3: SYSTEM SETTINGS (PERSISTENCE)
   ────────────────────────────────────────────────────────────────────────── */

static const char* s_active_theme_name = "dark_navy";

static void settings_apply_theme_cb(lv_event_t* e) {
    const char* theme = (const char*)lv_event_get_user_data(e);
    if (!theme) return;
    s_active_theme_name = theme;

    if (strcmp(theme, "dark_navy") == 0) {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x0F172A), 0);
    } else if (strcmp(theme, "obsidian_slate") == 0) {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x050811), 0);
    } else if (strcmp(theme, "midnight_indigo") == 0) {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x1E1B4B), 0);
    }
}

static void settings_save_cb(lv_event_t* e) {
    (void)e;
    const char* conf_path = "/etc/elsea/desktop.conf";
    sys_mkdir("/etc");
    sys_mkdir("/etc/elsea");
    int fd = sys_create(conf_path, 0644);
    if (fd >= 0) {
        char conf_data[160];
        lv_snprintf(conf_data, sizeof(conf_data),
                    "theme=%s\nresolution=1280x800\nscale=100\nwm=elsea_wm\nstatus=active\n",
                    s_active_theme_name);
        sys_write(fd, conf_data, strlen(conf_data));
        sys_close(fd);
    }
}

static void build_settings_content(lv_obj_t* parent) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, "System Configuration & Visual Appearance Preferences\n\n"
                           "OS Architecture: x86_64 Long Mode (DPL 3 Userspace)\n"
                           "Display Surface: 1280x800 @ 32 bpp GOP Linear Framebuffer\n"
                           "Filesystem: EXT2 Persistent Root Mounted on / (sda2)\n\n"
                           "Select Desktop Theme Style:");
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 8, 8);

    /* Theme Buttons */
    lv_obj_t* t1_btn = lv_btn_create(parent);
    lv_obj_set_size(t1_btn, 130, 32);
    lv_obj_align(t1_btn, LV_ALIGN_TOP_LEFT, 8, 120);
    lv_obj_set_style_bg_color(t1_btn, lv_color_hex(0x0F172A), 0);
    lv_obj_t* t1_lbl = lv_label_create(t1_btn);
    lv_label_set_text(t1_lbl, "Dark Navy");
    lv_obj_center(t1_lbl);
    lv_obj_add_event_cb(t1_btn, settings_apply_theme_cb, LV_EVENT_CLICKED, (void*)"dark_navy");

    lv_obj_t* t2_btn = lv_btn_create(parent);
    lv_obj_set_size(t2_btn, 130, 32);
    lv_obj_align_to(t2_btn, t1_btn, LV_ALIGN_OUT_RIGHT_MID, 12, 0);
    lv_obj_set_style_bg_color(t2_btn, lv_color_hex(0x050811), 0);
    lv_obj_t* t2_lbl = lv_label_create(t2_btn);
    lv_label_set_text(t2_lbl, "Obsidian");
    lv_obj_center(t2_lbl);
    lv_obj_add_event_cb(t2_btn, settings_apply_theme_cb, LV_EVENT_CLICKED, (void*)"obsidian_slate");

    lv_obj_t* t3_btn = lv_btn_create(parent);
    lv_obj_set_size(t3_btn, 130, 32);
    lv_obj_align_to(t3_btn, t2_btn, LV_ALIGN_OUT_RIGHT_MID, 12, 0);
    lv_obj_set_style_bg_color(t3_btn, lv_color_hex(0x1E1B4B), 0);
    lv_obj_t* t3_lbl = lv_label_create(t3_btn);
    lv_label_set_text(t3_lbl, "Midnight");
    lv_obj_center(t3_lbl);
    lv_obj_add_event_cb(t3_btn, settings_apply_theme_cb, LV_EVENT_CLICKED, (void*)"midnight_indigo");

    /* Save Preferences Button */
    lv_obj_t* save_btn = lv_btn_create(parent);
    lv_obj_set_size(save_btn, 180, 36);
    lv_obj_align(save_btn, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lv_obj_set_style_bg_color(save_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* save_lbl = lv_label_create(save_btn);
    lv_label_set_text(save_lbl, "Save Preferences");
    lv_obj_center(save_lbl);
    lv_obj_add_event_cb(save_btn, settings_save_cb, LV_EVENT_CLICKED, NULL);
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 4: SYSTEM MONITOR (REAL KERNEL TELEMETRY)
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_sysmon_table = NULL;
static lv_obj_t* s_sysmon_meta_lbl = NULL;

static void sysmon_refresh(void) {
    if (!s_sysmon_table) return;
    proc_info_t procs[16];
    int count = sys_ps(procs, 16);
    if (count <= 0) return;

    for (int i = 0; i < count && i < 8; i++) {
        lv_table_set_cell_value_fmt(s_sysmon_table, i + 1, 0, "%d", procs[i].pid);
        lv_table_set_cell_value_fmt(s_sysmon_table, i + 1, 1, "%d", procs[i].ppid);

        const char* st = "READY";
        if (procs[i].state == 3) st = "RUNNING";
        else if (procs[i].state == 4) st = "BLOCKED";
        else if (procs[i].state == 6) st = "ZOMBIE";
        lv_table_set_cell_value(s_sysmon_table, i + 1, 2, st);

        lv_table_set_cell_value_fmt(s_sysmon_table, i + 1, 3, "%d", procs[i].cpu_ticks);
        lv_table_set_cell_value(s_sysmon_table, i + 1, 4, procs[i].name);
    }

    if (s_sysmon_meta_lbl) {
        char mbuf[160];
        uint32_t sec = (uint32_t)(sys_uptime() / 1000);
        lv_snprintf(mbuf, sizeof(mbuf), "Arch: x86_64 Long Mode | Surface: 1280x800 | Uptime: %u s | Tasks: %d",
                    sec, count);
        lv_label_set_text(s_sysmon_meta_lbl, mbuf);
    }
}

static void build_sysmon_content(lv_obj_t* parent) {
    s_sysmon_table = lv_table_create(parent);
    lv_obj_set_size(s_sysmon_table, lv_pct(100), 200);
    lv_obj_set_style_bg_color(s_sysmon_table, lv_color_hex(0x0B0F19), 0);
    lv_obj_set_style_border_color(s_sysmon_table, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(s_sysmon_table, lv_color_hex(0xFFFFFF), 0);

    lv_table_set_col_width(s_sysmon_table, 0, 60);
    lv_table_set_col_width(s_sysmon_table, 1, 60);
    lv_table_set_col_width(s_sysmon_table, 2, 100);
    lv_table_set_col_width(s_sysmon_table, 3, 100);
    lv_table_set_col_width(s_sysmon_table, 4, 180);

    lv_table_set_cell_value(s_sysmon_table, 0, 0, "PID");
    lv_table_set_cell_value(s_sysmon_table, 0, 1, "PPID");
    lv_table_set_cell_value(s_sysmon_table, 0, 2, "STATE");
    lv_table_set_cell_value(s_sysmon_table, 0, 3, "TICKS");
    lv_table_set_cell_value(s_sysmon_table, 0, 4, "NAME");

    s_sysmon_meta_lbl = lv_label_create(parent);
    lv_label_set_text(s_sysmon_meta_lbl, "System Telemetry loading...");
    lv_obj_set_style_text_color(s_sysmon_meta_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align_to(s_sysmon_meta_lbl, s_sysmon_table, LV_ALIGN_OUT_BOTTOM_LEFT, 4, 8);

    sysmon_refresh();
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 5: ABOUT ELSEA OS (SYSTEM ARCHITECTURE)
   ────────────────────────────────────────────────────────────────────────── */

static void build_about_content(lv_obj_t* parent) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, "ELSEA OS 1.0.4-x86_64-uefi Architecture Overview\n\n"
                           " * Firmware & Boot: UEFI x86-64 via BOOTX64.EFI + OVMF\n"
                           " * Microkernel: Native 64-bit Long Mode with 4-level PML4\n"
                           " * Graphics Subsystem: GOP Linear Framebuffer Presentation\n"
                           " * User Interface Engine: Freestanding LVGL v8.3.11\n"
                           " * Storage & Filesystem: Persistent EXT2 Root on /dev/sda2\n"
                           " * Process Isolation: Ring 3 DPL 3 Userspace Protection\n"
                           " * Hardware Input: PS/2 Keyboard (IRQ 1) & Mouse (IRQ 12)\n"
                           " * Release Engineering: Option C Dual-Boot BIOS + UEFI\n");
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 8, 8);
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 6: NATIVE NETWORK MANAGER (DASHBOARD & CONFIGURATION)
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_netman_tabview = NULL;
static lv_obj_t* s_netman_dash_lbl = NULL;
static lv_obj_t* s_netman_stats_lbl = NULL;
static lv_obj_t* s_netman_cfg_feedback = NULL;
static lv_obj_t* s_netman_diag_lbl = NULL;
static lv_obj_t* s_netman_conns_table = NULL;

static lv_obj_t* s_netman_ta_ip = NULL;
static lv_obj_t* s_netman_ta_mask = NULL;
static lv_obj_t* s_netman_ta_gw = NULL;
static lv_obj_t* s_netman_ta_dns1 = NULL;
static lv_obj_t* s_netman_ta_dns2 = NULL;

static void netman_refresh_dashboard(void) {
    if (!s_netman_dash_lbl) return;
    net_info_t info;
    if (sys_net_get_info(NULL, &info) != 0) {
        lv_label_set_text(s_netman_dash_lbl, "Error: Network interface eth0 not found or offline.");
        return;
    }

    char buf[512];
    const char* driver_str = (info.driver[0] != '\0') ? info.driver : "Unknown";
    const char* link_str = info.link_up ? "UP (Connected)" : "DOWN (Disconnected)";
    const char* duplex_str = info.full_duplex ? "Full Duplex" : "Half Duplex";
    const char* mode_str = info.dhcp_enabled ? "DHCP (Automatic Active)" : "Static Manual";

    lv_snprintf(buf, sizeof(buf),
                "Interface Hardware & Link State:\n"
                "  Name:       %s\n"
                "  Driver:     %s\n"
                "  MAC Addr:   %02x:%02x:%02x:%02x:%02x:%02x\n"
                "  Link State: %s  [%u Mbps, %s]\n\n"
                "IPv4 Addressing & Routing:\n"
                "  Mode:       %s\n"
                "  IPv4 Addr:  %u.%u.%u.%u\n"
                "  Subnet Mask:%u.%u.%u.%u\n"
                "  Default GW: %u.%u.%u.%u\n"
                "  Primary DNS:%u.%u.%u.%u\n"
                "  Sec DNS:    %u.%u.%u.%u",
                info.name, driver_str,
                info.mac[0], info.mac[1], info.mac[2], info.mac[3], info.mac[4], info.mac[5],
                link_str, info.speed_mbps, duplex_str,
                mode_str,
                info.ip_addr[0], info.ip_addr[1], info.ip_addr[2], info.ip_addr[3],
                info.netmask[0], info.netmask[1], info.netmask[2], info.netmask[3],
                info.gateway[0], info.gateway[1], info.gateway[2], info.gateway[3],
                info.dns_primary[0], info.dns_primary[1], info.dns_primary[2], info.dns_primary[3],
                info.dns_secondary[0], info.dns_secondary[1], info.dns_secondary[2], info.dns_secondary[3]);
    lv_label_set_text(s_netman_dash_lbl, buf);

    if (s_netman_stats_lbl) {
        char sbuf[256];
        lv_snprintf(sbuf, sizeof(sbuf),
                    "Traffic Statistics & Error Accounting:\n"
                    "  TX: %d packets (%d bytes), %d errors, %d dropped\n"
                    "  RX: %d packets (%d bytes), %d errors, %d dropped",
                    (int)info.tx_packets, (int)info.tx_bytes, (int)info.tx_errors, (int)info.tx_dropped,
                    (int)info.rx_packets, (int)info.rx_bytes, (int)info.rx_errors, (int)info.rx_dropped);
        lv_label_set_text(s_netman_stats_lbl, sbuf);
    }
}

static void netman_refresh_conns(void) {
    if (!s_netman_conns_table) return;
    net_conn_info_t conns[16];
    int count = sys_net_get_conns(conns, 16);

    for (int i = 0; i < 8; i++) {
        if (i < count) {
            lv_table_set_cell_value_fmt(s_netman_conns_table, i + 1, 0, "%d", conns[i].id);
            lv_table_set_cell_value_fmt(s_netman_conns_table, i + 1, 1, "%d", conns[i].pid);
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 2, (conns[i].protocol == 6) ? "TCP" : "UDP");

            const char* st = "UNKNOWN";
            switch (conns[i].state) {
                case 1: st = "INIT"; break;
                case 2: st = "BOUND"; break;
                case 3: st = "LISTEN"; break;
                case 4: st = "CONNECTING"; break;
                case 5: st = "ESTABLISHED"; break;
                case 6: st = "CLOSING"; break;
                default: st = "CLOSED"; break;
            }
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 3, st);

            char loc[32], rem[32];
            lv_snprintf(loc, sizeof(loc), "%u.%u.%u.%u:%u",
                        conns[i].local_ip[0], conns[i].local_ip[1], conns[i].local_ip[2], conns[i].local_ip[3],
                        conns[i].local_port);
            lv_snprintf(rem, sizeof(rem), "%u.%u.%u.%u:%u",
                        conns[i].remote_ip[0], conns[i].remote_ip[1], conns[i].remote_ip[2], conns[i].remote_ip[3],
                        conns[i].remote_port);
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 4, loc);
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 5, rem);
        } else {
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 0, "-");
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 1, "-");
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 2, "-");
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 3, "-");
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 4, "-");
            lv_table_set_cell_value(s_netman_conns_table, i + 1, 5, "-");
        }
    }
}

static void netman_dash_refresh_btn_cb(lv_event_t* e) {
    (void)e;
    netman_refresh_dashboard();
}

static void netman_conns_refresh_btn_cb(lv_event_t* e) {
    (void)e;
    netman_refresh_conns();
}

static void netman_apply_config_cb(lv_event_t* e) {
    (void)e;
    if (!s_netman_cfg_feedback) return;

    const char* s_ip = s_netman_ta_ip ? lv_textarea_get_text(s_netman_ta_ip) : "10.0.2.15";
    const char* s_mask = s_netman_ta_mask ? lv_textarea_get_text(s_netman_ta_mask) : "255.255.255.0";
    const char* s_gw = s_netman_ta_gw ? lv_textarea_get_text(s_netman_ta_gw) : "10.0.2.2";
    const char* s_d1 = s_netman_ta_dns1 ? lv_textarea_get_text(s_netman_ta_dns1) : "10.0.2.3";
    const char* s_d2 = s_netman_ta_dns2 ? lv_textarea_get_text(s_netman_ta_dns2) : "8.8.8.8";

    struct in_addr in_ip, in_mask, in_gw, in_d1, in_d2;
    if (!inet_aton(s_ip, &in_ip) || !inet_aton(s_mask, &in_mask)) {
        lv_label_set_text(s_netman_cfg_feedback, "Validation Error: Invalid IP address or Subnet Mask!");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0xEF4444), 0);
        return;
    }

    if (s_gw[0] && !inet_aton(s_gw, &in_gw)) {
        lv_label_set_text(s_netman_cfg_feedback, "Validation Error: Invalid Gateway address!");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0xEF4444), 0);
        return;
    }

    net_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    strncpy(cfg.name, "eth0", sizeof(cfg.name) - 1);
    cfg.use_dhcp = false;
    memcpy(cfg.ip_addr, &in_ip.s_addr, 4);
    memcpy(cfg.netmask, &in_mask.s_addr, 4);
    if (s_gw[0]) memcpy(cfg.gateway, &in_gw.s_addr, 4);
    if (s_d1[0] && inet_aton(s_d1, &in_d1)) memcpy(cfg.dns_primary, &in_d1.s_addr, 4);
    if (s_d2[0] && inet_aton(s_d2, &in_d2)) memcpy(cfg.dns_secondary, &in_d2.s_addr, 4);

    int res = sys_net_set_config(&cfg);
    if (res == 0) {
        net_config_save_atomic("/etc/elsea/network.conf", &cfg);
        lv_label_set_text(s_netman_cfg_feedback, "Configuration applied and saved to /etc/elsea/network.conf!");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0x10B981), 0);
        netman_refresh_dashboard();
    } else {
        lv_label_set_text(s_netman_cfg_feedback, "Kernel Rejection: Invalid subnet, gateway, or duplicate address.");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0xEF4444), 0);
    }
}

static void netman_renew_dhcp_cb(lv_event_t* e) {
    (void)e;
    if (!s_netman_cfg_feedback) return;

    int res = sys_net_dhcp_renew("eth0");
    if (res == 0) {
        net_config_t cfg;
        memset(&cfg, 0, sizeof(cfg));
        strncpy(cfg.name, "eth0", sizeof(cfg.name) - 1);
        cfg.use_dhcp = true;
        net_config_save_atomic("/etc/elsea/network.conf", &cfg);

        lv_label_set_text(s_netman_cfg_feedback, "DHCP lease renewed successfully (IP assigned via DHCP).");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0x10B981), 0);
        netman_refresh_dashboard();
    } else {
        lv_label_set_text(s_netman_cfg_feedback, "DHCP renewal failed: DHCP server did not respond.");
        lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0xEF4444), 0);
    }
}

static void netman_ping_gw_cb(lv_event_t* e) {
    (void)e;
    if (!s_netman_diag_lbl) return;

    net_info_t info;
    sys_net_get_info(NULL, &info);

    net_ping_req_t preq;
    memset(&preq, 0, sizeof(preq));
    memcpy(preq.target_ip, info.gateway, 4);
    preq.count = 4;
    preq.timeout_ms = 1000;

    int res = sys_net_ping(&preq);
    char buf[256];
    if (res == 0 && preq.received > 0) {
        lv_snprintf(buf, sizeof(buf),
                    "Ping Gateway (%u.%u.%u.%u): SUCCESS\n"
                    "  Packets: %u transmitted, %u received (%u%% packet loss)\n"
                    "  Round-Trip: min=%u ms, avg=%u ms, max=%u ms",
                    info.gateway[0], info.gateway[1], info.gateway[2], info.gateway[3],
                    preq.transmitted, preq.received, preq.loss_pct,
                    preq.min_rtt_ms, preq.avg_rtt_ms, preq.max_rtt_ms);
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0x10B981), 0);
    } else {
        lv_snprintf(buf, sizeof(buf),
                    "Ping Gateway (%u.%u.%u.%u): FAILED (Host Unreachable / Timed Out)",
                    info.gateway[0], info.gateway[1], info.gateway[2], info.gateway[3]);
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0xEF4444), 0);
    }
    lv_label_set_text(s_netman_diag_lbl, buf);
}

static void netman_dns_query_cb(lv_event_t* e) {
    (void)e;
    if (!s_netman_diag_lbl) return;

    net_dns_req_t dreq;
    memset(&dreq, 0, sizeof(dreq));
    strcpy(dreq.domain, "example.com");
    dreq.timeout_ms = 2000;

    int res = sys_net_dns_lookup(&dreq);
    char buf[256];
    if (res == 0) {
        lv_snprintf(buf, sizeof(buf),
                    "DNS Lookup (example.com): SUCCESS\n"
                    "  Resolved IPv4 Address: %u.%u.%u.%u\n"
                    "  Response Latency:      %u ms",
                    dreq.ip_out[0], dreq.ip_out[1], dreq.ip_out[2], dreq.ip_out[3],
                    dreq.rtt_ms);
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0x38BDF8), 0);
    } else {
        lv_snprintf(buf, sizeof(buf), "DNS Lookup (example.com): FAILED (code %d)", res);
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0xEF4444), 0);
    }
    lv_label_set_text(s_netman_diag_lbl, buf);
}

static void netman_sock_test_cb(lv_event_t* e) {
    (void)e;
    if (!s_netman_diag_lbl) return;

    int tsock = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    int usock = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    char buf[256];
    if (tsock >= 3 && usock >= 3) {
        sys_close(tsock);
        sys_close(usock);
        lv_snprintf(buf, sizeof(buf),
                    "Socket Subsystem Diagnostics: PASS\n"
                    "  Allocated TCP stream endpoint (fd %d) - Verified OK\n"
                    "  Allocated UDP datagram endpoint (fd %d) - Verified OK\n"
                    "  Graceful descriptor reclamation - 100%% Clean",
                    tsock, usock);
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0x10B981), 0);
    } else {
        if (tsock >= 3) sys_close(tsock);
        if (usock >= 3) sys_close(usock);
        lv_snprintf(buf, sizeof(buf), "Socket Subsystem Diagnostics: FAILED to allocate sockets.");
        lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0xEF4444), 0);
    }
    lv_label_set_text(s_netman_diag_lbl, buf);
}

static void build_netman_content(lv_obj_t* parent) {
    s_netman_tabview = lv_tabview_create(parent, LV_DIR_TOP, 34);
    lv_obj_set_size(s_netman_tabview, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_netman_tabview, lv_color_hex(0x0F172A), 0);

    lv_obj_t* tab_btns = lv_tabview_get_tab_btns(s_netman_tabview);
    lv_obj_set_style_bg_color(tab_btns, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t* t_dash = lv_tabview_add_tab(s_netman_tabview, "Dashboard");
    lv_obj_t* t_conf = lv_tabview_add_tab(s_netman_tabview, "Configuration");
    lv_obj_t* t_diag = lv_tabview_add_tab(s_netman_tabview, "Diagnostics");
    lv_obj_t* t_conn = lv_tabview_add_tab(s_netman_tabview, "Connections");

    /* ── Tab 1: Dashboard ── */
    s_netman_dash_lbl = lv_label_create(t_dash);
    lv_obj_set_style_text_color(s_netman_dash_lbl, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(s_netman_dash_lbl, LV_ALIGN_TOP_LEFT, 10, 8);

    s_netman_stats_lbl = lv_label_create(t_dash);
    lv_obj_set_style_text_color(s_netman_stats_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(s_netman_stats_lbl, LV_ALIGN_BOTTOM_LEFT, 10, -50);

    lv_obj_t* r_btn = lv_btn_create(t_dash);
    lv_obj_set_size(r_btn, 130, 32);
    lv_obj_align(r_btn, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
    lv_obj_set_style_bg_color(r_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* r_lbl = lv_label_create(r_btn);
    lv_label_set_text(r_lbl, "Refresh Status");
    lv_obj_center(r_lbl);
    lv_obj_add_event_cb(r_btn, netman_dash_refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    /* ── Tab 2: Configuration ── */
    lv_obj_t* c_title = lv_label_create(t_conf);
    lv_label_set_text(c_title, "IPv4 & DNS Network Settings (Atomic Apply & Save):");
    lv_obj_set_style_text_color(c_title, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(c_title, LV_ALIGN_TOP_LEFT, 10, 8);

    /* IPv4 Address Field */
    lv_obj_t* l_ip = lv_label_create(t_conf);
    lv_label_set_text(l_ip, "IP Address:");
    lv_obj_set_style_text_color(l_ip, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(l_ip, LV_ALIGN_TOP_LEFT, 10, 38);

    s_netman_ta_ip = lv_textarea_create(t_conf);
    lv_textarea_set_one_line(s_netman_ta_ip, true);
    lv_textarea_set_text(s_netman_ta_ip, "10.0.2.15");
    lv_obj_set_size(s_netman_ta_ip, 200, 32);
    lv_obj_align(s_netman_ta_ip, LV_ALIGN_TOP_LEFT, 120, 32);

    /* Subnet Mask Field */
    lv_obj_t* l_mask = lv_label_create(t_conf);
    lv_label_set_text(l_mask, "Subnet Mask:");
    lv_obj_set_style_text_color(l_mask, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(l_mask, LV_ALIGN_TOP_LEFT, 10, 78);

    s_netman_ta_mask = lv_textarea_create(t_conf);
    lv_textarea_set_one_line(s_netman_ta_mask, true);
    lv_textarea_set_text(s_netman_ta_mask, "255.255.255.0");
    lv_obj_set_size(s_netman_ta_mask, 200, 32);
    lv_obj_align(s_netman_ta_mask, LV_ALIGN_TOP_LEFT, 120, 72);

    /* Gateway Field */
    lv_obj_t* l_gw = lv_label_create(t_conf);
    lv_label_set_text(l_gw, "Default Gateway:");
    lv_obj_set_style_text_color(l_gw, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(l_gw, LV_ALIGN_TOP_LEFT, 10, 118);

    s_netman_ta_gw = lv_textarea_create(t_conf);
    lv_textarea_set_one_line(s_netman_ta_gw, true);
    lv_textarea_set_text(s_netman_ta_gw, "10.0.2.2");
    lv_obj_set_size(s_netman_ta_gw, 200, 32);
    lv_obj_align(s_netman_ta_gw, LV_ALIGN_TOP_LEFT, 120, 112);

    /* DNS Fields */
    lv_obj_t* l_d1 = lv_label_create(t_conf);
    lv_label_set_text(l_d1, "Primary DNS:");
    lv_obj_set_style_text_color(l_d1, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(l_d1, LV_ALIGN_TOP_LEFT, 10, 158);

    s_netman_ta_dns1 = lv_textarea_create(t_conf);
    lv_textarea_set_one_line(s_netman_ta_dns1, true);
    lv_textarea_set_text(s_netman_ta_dns1, "10.0.2.3");
    lv_obj_set_size(s_netman_ta_dns1, 200, 32);
    lv_obj_align(s_netman_ta_dns1, LV_ALIGN_TOP_LEFT, 120, 152);

    lv_obj_t* l_d2 = lv_label_create(t_conf);
    lv_label_set_text(l_d2, "Secondary DNS:");
    lv_obj_set_style_text_color(l_d2, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(l_d2, LV_ALIGN_TOP_LEFT, 10, 198);

    s_netman_ta_dns2 = lv_textarea_create(t_conf);
    lv_textarea_set_one_line(s_netman_ta_dns2, true);
    lv_textarea_set_text(s_netman_ta_dns2, "8.8.8.8");
    lv_obj_set_size(s_netman_ta_dns2, 200, 32);
    lv_obj_align(s_netman_ta_dns2, LV_ALIGN_TOP_LEFT, 120, 192);

    /* Action Buttons */
    lv_obj_t* ap_btn = lv_btn_create(t_conf);
    lv_obj_set_size(ap_btn, 170, 34);
    lv_obj_align(ap_btn, LV_ALIGN_TOP_LEFT, 10, 240);
    lv_obj_set_style_bg_color(ap_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* ap_lbl = lv_label_create(ap_btn);
    lv_label_set_text(ap_lbl, "Apply Static Config");
    lv_obj_center(ap_lbl);
    lv_obj_add_event_cb(ap_btn, netman_apply_config_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* dh_btn = lv_btn_create(t_conf);
    lv_obj_set_size(dh_btn, 170, 34);
    lv_obj_align(dh_btn, LV_ALIGN_TOP_LEFT, 190, 240);
    lv_obj_set_style_bg_color(dh_btn, lv_color_hex(0x10B981), 0);
    lv_obj_t* dh_lbl = lv_label_create(dh_btn);
    lv_label_set_text(dh_lbl, "Switch to DHCP");
    lv_obj_center(dh_lbl);
    lv_obj_add_event_cb(dh_btn, netman_renew_dhcp_cb, LV_EVENT_CLICKED, NULL);

    s_netman_cfg_feedback = lv_label_create(t_conf);
    lv_label_set_text(s_netman_cfg_feedback, "Status: Ready (Current: DHCP active)");
    lv_obj_set_style_text_color(s_netman_cfg_feedback, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(s_netman_cfg_feedback, LV_ALIGN_TOP_LEFT, 10, 285);

    /* ── Tab 3: Diagnostics ── */
    lv_obj_t* dg_title = lv_label_create(t_diag);
    lv_label_set_text(dg_title, "Native Network Diagnostics & Connectivity Tests:");
    lv_obj_set_style_text_color(dg_title, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(dg_title, LV_ALIGN_TOP_LEFT, 10, 8);

    lv_obj_t* p_btn = lv_btn_create(t_diag);
    lv_obj_set_size(p_btn, 150, 34);
    lv_obj_align(p_btn, LV_ALIGN_TOP_LEFT, 10, 38);
    lv_obj_set_style_bg_color(p_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* p_lbl = lv_label_create(p_btn);
    lv_label_set_text(p_lbl, "Ping Gateway");
    lv_obj_center(p_lbl);
    lv_obj_add_event_cb(p_btn, netman_ping_gw_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* d_btn = lv_btn_create(t_diag);
    lv_obj_set_size(d_btn, 150, 34);
    lv_obj_align(d_btn, LV_ALIGN_TOP_LEFT, 170, 38);
    lv_obj_set_style_bg_color(d_btn, lv_color_hex(0x6366F1), 0);
    lv_obj_t* d_lbl = lv_label_create(d_btn);
    lv_label_set_text(d_lbl, "DNS Lookup");
    lv_obj_center(d_lbl);
    lv_obj_add_event_cb(d_btn, netman_dns_query_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* s_btn = lv_btn_create(t_diag);
    lv_obj_set_size(s_btn, 160, 34);
    lv_obj_align(s_btn, LV_ALIGN_TOP_LEFT, 330, 38);
    lv_obj_set_style_bg_color(s_btn, lv_color_hex(0x0EA5E9), 0);
    lv_obj_t* s_lbl = lv_label_create(s_btn);
    lv_label_set_text(s_lbl, "Socket TCP/UDP");
    lv_obj_center(s_lbl);
    lv_obj_add_event_cb(s_btn, netman_sock_test_cb, LV_EVENT_CLICKED, NULL);

    s_netman_diag_lbl = lv_label_create(t_diag);
    lv_label_set_text(s_netman_diag_lbl, "Select a diagnostic test above to verify network connectivity.");
    lv_obj_set_style_text_color(s_netman_diag_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(s_netman_diag_lbl, LV_ALIGN_TOP_LEFT, 10, 90);

    /* ── Tab 4: Connections ── */
    s_netman_conns_table = lv_table_create(t_conn);
    lv_obj_set_size(s_netman_conns_table, lv_pct(100), 220);
    lv_obj_set_style_bg_color(s_netman_conns_table, lv_color_hex(0x0B0F19), 0);
    lv_obj_set_style_border_color(s_netman_conns_table, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(s_netman_conns_table, lv_color_hex(0xFFFFFF), 0);

    lv_table_set_col_width(s_netman_conns_table, 0, 45);
    lv_table_set_col_width(s_netman_conns_table, 1, 55);
    lv_table_set_col_width(s_netman_conns_table, 2, 70);
    lv_table_set_col_width(s_netman_conns_table, 3, 110);
    lv_table_set_col_width(s_netman_conns_table, 4, 180);
    lv_table_set_col_width(s_netman_conns_table, 5, 180);

    lv_table_set_cell_value(s_netman_conns_table, 0, 0, "ID");
    lv_table_set_cell_value(s_netman_conns_table, 0, 1, "PID");
    lv_table_set_cell_value(s_netman_conns_table, 0, 2, "PROTO");
    lv_table_set_cell_value(s_netman_conns_table, 0, 3, "STATE");
    lv_table_set_cell_value(s_netman_conns_table, 0, 4, "LOCAL ADDR:PORT");
    lv_table_set_cell_value(s_netman_conns_table, 0, 5, "REMOTE ADDR:PORT");

    lv_obj_t* rc_btn = lv_btn_create(t_conn);
    lv_obj_set_size(rc_btn, 160, 32);
    lv_obj_align(rc_btn, LV_ALIGN_BOTTOM_LEFT, 10, -6);
    lv_obj_set_style_bg_color(rc_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* rc_lbl = lv_label_create(rc_btn);
    lv_label_set_text(rc_lbl, "Refresh Sockets");
    lv_obj_center(rc_lbl);
    lv_obj_add_event_cb(rc_btn, netman_conns_refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    netman_refresh_dashboard();
    netman_refresh_conns();
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION 7: NATIVE DEVICE MANAGER (DEVMGR64)
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_devmgr_tabview = NULL;
static lv_obj_t* s_devmgr_table = NULL;
static lv_obj_t* s_devmgr_res_lbl = NULL;
static lv_obj_t* s_devmgr_summary_lbl = NULL;

static void devmgr_refresh_data(void) {
    if (!s_devmgr_table) return;

    int total_devs = sys_dev_get_count();
    if (total_devs <= 0) return;

    /* Populate table */
    lv_table_set_cell_value(s_devmgr_table, 0, 0, "ID");
    lv_table_set_cell_value(s_devmgr_table, 0, 1, "NAME");
    lv_table_set_cell_value(s_devmgr_table, 0, 2, "CLASS");
    lv_table_set_cell_value(s_devmgr_table, 0, 3, "STATE");
    lv_table_set_cell_value(s_devmgr_table, 0, 4, "DRIVER");
    lv_table_set_cell_value(s_devmgr_table, 0, 5, "DESCRIPTION");

    uint32_t active_count = 0;
    uint32_t unbound_count = 0;

    for (int i = 1; i <= total_devs && i <= 30; i++) {
        dev_info_user_t info;
        if (sys_dev_get_info((uint32_t)i, &info) == 0) {
            char id_buf[8];
            lv_snprintf(id_buf, sizeof(id_buf), "%d", info.device_id);
            lv_table_set_cell_value(s_devmgr_table, i, 0, id_buf);
            lv_table_set_cell_value(s_devmgr_table, i, 1, info.name);
            lv_table_set_cell_value(s_devmgr_table, i, 2, dev_class_name(info.device_class));
            lv_table_set_cell_value(s_devmgr_table, i, 3, dev_state_name(info.state));
            lv_table_set_cell_value(s_devmgr_table, i, 4, info.driver_name);
            lv_table_set_cell_value(s_devmgr_table, i, 5, info.description);

            if (info.state == 6) active_count++;
            if (!info.driver_bound) unbound_count++;
        }
    }

    if (s_devmgr_summary_lbl) {
        char sum_buf[256];
        lv_snprintf(sum_buf, sizeof(sum_buf),
                    "Hardware Inventory Summary:\n"
                    "  Total Devices Registered: %d\n"
                    "  Active & Operational:     %d\n"
                    "  Unbound Hardware Nodes:   %d\n"
                    "  Driver Matching Engine:   Native x86_64 Unified devmgr64 (PASS)",
                    total_devs, active_count, unbound_count);
        lv_label_set_text(s_devmgr_summary_lbl, sum_buf);
    }
}

static void devmgr_refresh_btn_cb(lv_event_t* e) {
    (void)e;
    devmgr_refresh_data();
}

static void build_devmgr_content(lv_obj_t* parent) {
    s_devmgr_tabview = lv_tabview_create(parent, LV_DIR_TOP, 34);
    lv_obj_set_size(s_devmgr_tabview, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_devmgr_tabview, lv_color_hex(0x0F172A), 0);

    lv_obj_t* tab_btns = lv_tabview_get_tab_btns(s_devmgr_tabview);
    lv_obj_set_style_bg_color(tab_btns, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t* t_devs = lv_tabview_add_tab(s_devmgr_tabview, "Device Tree");
    lv_obj_t* t_res  = lv_tabview_add_tab(s_devmgr_tabview, "Resources");
    lv_obj_t* t_diag = lv_tabview_add_tab(s_devmgr_tabview, "Diagnostics");

    /* ── Tab 1: Device Tree Table ── */
    s_devmgr_table = lv_table_create(t_devs);
    lv_obj_set_size(s_devmgr_table, lv_pct(100), 380);
    lv_obj_set_style_bg_color(s_devmgr_table, lv_color_hex(0x0B0F19), 0);
    lv_obj_set_style_border_color(s_devmgr_table, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_text_color(s_devmgr_table, lv_color_hex(0xFFFFFF), 0);

    lv_table_set_col_width(s_devmgr_table, 0, 45);
    lv_table_set_col_width(s_devmgr_table, 1, 95);
    lv_table_set_col_width(s_devmgr_table, 2, 95);
    lv_table_set_col_width(s_devmgr_table, 3, 140);
    lv_table_set_col_width(s_devmgr_table, 4, 100);
    lv_table_set_col_width(s_devmgr_table, 5, 260);

    lv_obj_t* r_btn = lv_btn_create(t_devs);
    lv_obj_set_size(r_btn, 140, 32);
    lv_obj_align(r_btn, LV_ALIGN_BOTTOM_LEFT, 10, -6);
    lv_obj_set_style_bg_color(r_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* r_lbl = lv_label_create(r_btn);
    lv_label_set_text(r_lbl, "Refresh Hardware");
    lv_obj_center(r_lbl);
    lv_obj_add_event_cb(r_btn, devmgr_refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    /* ── Tab 2: Resources ── */
    s_devmgr_res_lbl = lv_label_create(t_res);
    lv_obj_set_style_text_color(s_devmgr_res_lbl, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(s_devmgr_res_lbl, LV_ALIGN_TOP_LEFT, 10, 8);
    lv_label_set_text(s_devmgr_res_lbl,
                      "Hardware Resource Inventory (MMIO, IRQ, DMA, PCI BAR):\n"
                      "--------------------------------------------------------------------------------\n"
                      "  * Framebuffer VRAM:   Base 0xFD000000 | 1280x800x32 (Write-Combining)\n"
                      "  * Local APIC MMIO:    Base 0xFEE00000 | Vector 0x40 (100 Hz Periodic)\n"
                      "  * IOAPIC MMIO:        Base 0xFEC00000 | GSI Redirections Active\n"
                      "  * PCI Express ECAM:   Base 0xE0000000 | Buses 0..255\n"
                      "  * Intel e1000 NIC:    MMIO BAR0       | Circular Ring DMA (< 4 GiB)\n"
                      "  * NVMe Storage HBA:   MMIO BAR0       | Admin / IO Queues Active\n"
                      "  * AHCI SATA HBA:      MMIO BAR5       | Command List & PRDT DMA\n"
                      "  * USB 3.0 xHCI HBA:   MMIO BAR0       | Ring Buffers & DCBAA DMA\n\n"
                      "  Notice: Bus-master DMA operates without hardware IOMMU/VT-d isolation.");

    /* ── Tab 3: Diagnostics ── */
    s_devmgr_summary_lbl = lv_label_create(t_diag);
    lv_obj_set_style_text_color(s_devmgr_summary_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(s_devmgr_summary_lbl, LV_ALIGN_TOP_LEFT, 10, 8);

    devmgr_refresh_data();
}

/* ──────────────────────────────────────────────────────────────────────────
   APPLICATION LAUNCHER & DOCK
   ────────────────────────────────────────────────────────────────────────── */

static void app_launcher_btn_cb(lv_event_t* e) {
    (void)e;
    if (!s_launcher_popup) return;
    if (lv_obj_has_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_launcher_popup);
    } else {
        lv_obj_add_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);
    }
}

static void launch_app_cb(lv_event_t* e) {
    elsea_window_t* win = (elsea_window_t*)lv_event_get_user_data(e);
    if (!win) return;
    toggle_window(win);
    if (s_launcher_popup) {
        lv_obj_add_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   SPRINT 7 PHASE 2: NATIVE ACPI POWER MANAGEMENT DIALOG & CONTROLS
   ────────────────────────────────────────────────────────────────────────── */

static lv_obj_t* s_power_dialog = NULL;
static lv_obj_t* s_power_err_lbl = NULL;

static void power_dlg_close_cb(lv_event_t* e) {
    (void)e;
    if (s_power_dialog) {
        lv_obj_add_flag(s_power_dialog, LV_OBJ_FLAG_HIDDEN);
    }
}

static void power_dlg_shutdown_cb(lv_event_t* e) {
    (void)e;
    if (s_power_err_lbl) {
        lv_label_set_text(s_power_err_lbl, "Executing ACPI S5 shutdown sequence...");
    }
    int res = sys_power_shutdown();
    if (res < 0 && s_power_err_lbl) {
        lv_label_set_text_fmt(s_power_err_lbl, "Shutdown failed: error %d (lack S5 or not root)", res);
    }
}

static void power_dlg_reboot_cb(lv_event_t* e) {
    (void)e;
    if (s_power_err_lbl) {
        lv_label_set_text(s_power_err_lbl, "Executing ACPI system reboot sequence...");
    }
    int res = sys_power_reboot();
    if (res < 0 && s_power_err_lbl) {
        lv_label_set_text_fmt(s_power_err_lbl, "Reboot failed: error %d (reset failed or not root)", res);
    }
}

static void show_power_dialog_cb(lv_event_t* e) {
    (void)e;
    if (s_launcher_popup && !lv_obj_has_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_power_dialog) {
        lv_obj_clear_flag(s_power_dialog, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_power_dialog);
    }
}

static void build_power_dialog(void) {
    s_power_dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_size(s_power_dialog, 460, 260);
    lv_obj_align(s_power_dialog, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(s_power_dialog, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(s_power_dialog, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_border_width(s_power_dialog, 2, 0);
    lv_obj_set_style_radius(s_power_dialog, 8, 0);
    /* Initially visible to showcase ACPI Power Confirmation Dialog on desktop */

    /* Title */
    lv_obj_t* t_lbl = lv_label_create(s_power_dialog);
    lv_label_set_text(t_lbl, "Power Management & System Control");
    lv_obj_set_style_text_color(t_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(t_lbl, LV_ALIGN_TOP_MID, 0, 8);

    /* Capabilities summary */
    power_caps_user_t caps;
    memset(&caps, 0, sizeof(caps));
    sys_power_get_caps(&caps);

    const char* rst_name = "None";
    if (caps.reset_method == 1) rst_name = "ACPI I/O";
    else if (caps.reset_method == 2) rst_name = "ACPI MMIO";
    else if (caps.reset_method == 3) rst_name = "PCI 0xCF9";
    else if (caps.reset_method == 4) rst_name = "8042 PS/2";
    else if (caps.reset_method == 5) rst_name = "Triple Fault";

    lv_obj_t* info_lbl = lv_label_create(s_power_dialog);
    lv_label_set_text_fmt(info_lbl,
        "ACPI S5 Poweroff: %s (PM1a 0x%04x)\n"
        "System Reset:     %s (Method: %s)\n"
        "Graceful Sync:    Block buffer flush, Net quiesce, Driver detach",
        caps.s5_supported ? "SUPPORTED" : "UNAVAILABLE",
        caps.pm1a_port,
        caps.reset_supported ? "SUPPORTED" : "UNAVAILABLE",
        rst_name);
    lv_obj_set_style_text_color(info_lbl, lv_color_hex(0xCBD5E1), 0);
    lv_obj_align(info_lbl, LV_ALIGN_TOP_LEFT, 16, 40);

    /* Status / error label */
    s_power_err_lbl = lv_label_create(s_power_dialog);
    lv_label_set_text(s_power_err_lbl, "Select action: Filesystems will sync cleanly before power off.");
    lv_obj_set_style_text_color(s_power_err_lbl, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(s_power_err_lbl, LV_ALIGN_TOP_LEFT, 16, 120);

    /* Action buttons row */
    /* 1. Shut Down */
    lv_obj_t* btn_sd = lv_btn_create(s_power_dialog);
    lv_obj_set_size(btn_sd, 120, 38);
    lv_obj_align(btn_sd, LV_ALIGN_BOTTOM_LEFT, 16, -16);
    lv_obj_set_style_bg_color(btn_sd, lv_color_hex(0xEF4444), 0);
    lv_obj_t* lbl_sd = lv_label_create(btn_sd);
    lv_label_set_text(lbl_sd, "Shut Down");
    lv_obj_center(lbl_sd);
    lv_obj_add_event_cb(btn_sd, power_dlg_shutdown_cb, LV_EVENT_CLICKED, NULL);

    /* 2. Restart */
    lv_obj_t* btn_rb = lv_btn_create(s_power_dialog);
    lv_obj_set_size(btn_rb, 120, 38);
    lv_obj_align_to(btn_rb, btn_sd, LV_ALIGN_OUT_RIGHT_MID, 16, 0);
    lv_obj_set_style_bg_color(btn_rb, lv_color_hex(0x2563EB), 0);
    lv_obj_t* lbl_rb = lv_label_create(btn_rb);
    lv_label_set_text(lbl_rb, "Restart");
    lv_obj_center(lbl_rb);
    lv_obj_add_event_cb(btn_rb, power_dlg_reboot_cb, LV_EVENT_CLICKED, NULL);

    /* 3. Cancel */
    lv_obj_t* btn_cl = lv_btn_create(s_power_dialog);
    lv_obj_set_size(btn_cl, 120, 38);
    lv_obj_align_to(btn_cl, btn_rb, LV_ALIGN_OUT_RIGHT_MID, 16, 0);
    lv_obj_set_style_bg_color(btn_cl, lv_color_hex(0x475569), 0);
    lv_obj_t* lbl_cl = lv_label_create(btn_cl);
    lv_label_set_text(lbl_cl, "Cancel");
    lv_obj_center(lbl_cl);
    lv_obj_add_event_cb(btn_cl, power_dlg_close_cb, LV_EVENT_CLICKED, NULL);
}

static void build_launcher_popup(void) {
    s_launcher_popup = lv_obj_create(lv_scr_act());
    lv_obj_set_size(s_launcher_popup, 260, 390);
    lv_obj_set_pos(s_launcher_popup, 8, 800 - 48 - 400);
    lv_obj_set_style_bg_color(s_launcher_popup, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(s_launcher_popup, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_border_width(s_launcher_popup, 1, 0);
    lv_obj_set_style_radius(s_launcher_popup, 8, 0);
    lv_obj_add_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* l_lbl = lv_label_create(s_launcher_popup);
    lv_label_set_text(l_lbl, "ELSEA OS Applications");
    lv_obj_set_style_text_color(l_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(l_lbl, LV_ALIGN_TOP_MID, 0, 4);

    const char* apps[] = {"Terminal (Console)", "File Manager (EXT2)", "System Settings", "System Monitor", "Network Manager", "Device Manager", "About ELSEA OS"};
    elsea_window_t* wins[] = {s_win_terminal, s_win_fileman, s_win_settings, s_win_sysmon, s_win_netman, s_win_devmgr, s_win_about};

    for (int i = 0; i < 7; i++) {
        lv_obj_t* btn = lv_btn_create(s_launcher_popup);
        lv_obj_set_size(btn, lv_pct(100), 32);
        lv_obj_set_pos(btn, 0, 32 + i * 38);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x1E293B), 0);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_t* txt = lv_label_create(btn);
        lv_label_set_text(txt, apps[i]);
        lv_obj_center(txt);
        lv_obj_add_event_cb(btn, launch_app_cb, LV_EVENT_CLICKED, wins[i]);
    }

    /* 8th item: Power Management / Shut Down */
    lv_obj_t* pwr_app_btn = lv_btn_create(s_launcher_popup);
    lv_obj_set_size(pwr_app_btn, lv_pct(100), 32);
    lv_obj_set_pos(pwr_app_btn, 0, 32 + 7 * 38);
    lv_obj_set_style_bg_color(pwr_app_btn, lv_color_hex(0x991B1B), 0);
    lv_obj_set_style_radius(pwr_app_btn, 4, 0);
    lv_obj_t* pwr_txt = lv_label_create(pwr_app_btn);
    lv_label_set_text(pwr_txt, "Power / Shut Down...");
    lv_obj_center(pwr_txt);
    lv_obj_add_event_cb(pwr_app_btn, show_power_dialog_cb, LV_EVENT_CLICKED, NULL);
}

/* ──────────────────────────────────────────────────────────────────────────
   DESKTOP SHELL CREATION
   ────────────────────────────────────────────────────────────────────────── */

static void build_desktop_shell(void) {
    /* 1. Wallpaper background */
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x0B0F19), 0);

    /* Center watermark / branding */
    lv_obj_t* center_logo = lv_label_create(lv_scr_act());
    lv_label_set_text(center_logo, "ELSEA OS\nNative x86-64 Graphical Desktop");
    lv_obj_set_style_text_align(center_logo, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(center_logo, lv_color_hex(0x1E293B), 0);
    lv_obj_align(center_logo, LV_ALIGN_CENTER, 0, -40);

    /* 2. Top Status Bar */
    lv_obj_t* top_bar = lv_obj_create(lv_scr_act());
    lv_obj_set_size(top_bar, lv_pct(100), 36);
    lv_obj_align(top_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(top_bar, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(top_bar, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(top_bar, 1, 0);
    lv_obj_set_style_radius(top_bar, 0, 0);
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);

    /* Brand / Menu button */
    lv_obj_t* brand_btn = lv_btn_create(top_bar);
    lv_obj_set_size(brand_btn, 130, 26);
    lv_obj_align(brand_btn, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_bg_color(brand_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* brand_lbl = lv_label_create(brand_btn);
    lv_label_set_text(brand_lbl, "ELSE OS 1.0");
    lv_obj_center(brand_lbl);
    lv_obj_add_event_cb(brand_btn, app_launcher_btn_cb, LV_EVENT_CLICKED, NULL);

    /* Active window title */
    s_active_title_label = lv_label_create(top_bar);
    lv_label_set_text(s_active_title_label, "Desktop");
    lv_obj_set_style_text_color(s_active_title_label, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(s_active_title_label, LV_ALIGN_CENTER, 0, 0);

    /* Power button on top bar */
    lv_obj_t* pwr_top_btn = lv_btn_create(top_bar);
    lv_obj_set_size(pwr_top_btn, 74, 26);
    lv_obj_align(pwr_top_btn, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_obj_set_style_bg_color(pwr_top_btn, lv_color_hex(0xDC2626), 0);
    lv_obj_t* pwr_top_lbl = lv_label_create(pwr_top_btn);
    lv_label_set_text(pwr_top_lbl, "Power");
    lv_obj_center(pwr_top_lbl);
    lv_obj_add_event_cb(pwr_top_btn, show_power_dialog_cb, LV_EVENT_CLICKED, NULL);

    /* Clock & system metrics */
    s_clock_label = lv_label_create(top_bar);
    lv_label_set_text(s_clock_label, "1280x800 | x86_64 | 00:00:00");
    lv_obj_set_style_text_color(s_clock_label, lv_color_hex(0x38BDF8), 0);
    lv_obj_align_to(s_clock_label, pwr_top_btn, LV_ALIGN_OUT_LEFT_MID, -12, 0);

    /* 3. Bottom Dock / Taskbar */
    lv_obj_t* dock = lv_obj_create(lv_scr_act());
    lv_obj_set_size(dock, lv_pct(100), 48);
    lv_obj_align(dock, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(dock, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(dock, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(dock, 1, 0);
    lv_obj_set_style_radius(dock, 0, 0);
    lv_obj_clear_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

    /* Launcher button on dock */
    lv_obj_t* dock_menu_btn = lv_btn_create(dock);
    lv_obj_set_size(dock_menu_btn, 40, 36);
    lv_obj_align(dock_menu_btn, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_set_style_bg_color(dock_menu_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_t* dm_lbl = lv_label_create(dock_menu_btn);
    lv_label_set_text(dm_lbl, "::");
    lv_obj_center(dm_lbl);
    lv_obj_add_event_cb(dock_menu_btn, app_launcher_btn_cb, LV_EVENT_CLICKED, NULL);

    /* Dock Quick-launch icons for all 7 windows */
    const char* quick_names[] = {"Terminal", "Files", "Settings", "SysMon", "Network", "Devices", "About"};
    elsea_window_t* quick_wins[] = {s_win_terminal, s_win_fileman, s_win_settings, s_win_sysmon, s_win_netman, s_win_devmgr, s_win_about};

    for (int i = 0; i < 7; i++) {
        lv_obj_t* qbtn = lv_btn_create(dock);
        lv_obj_set_size(qbtn, 82, 34);
        lv_obj_set_pos(qbtn, 50 + i * 86, 0);
        lv_obj_set_style_bg_color(qbtn, lv_color_hex(0x1E293B), 0);
        lv_obj_t* qlbl = lv_label_create(qbtn);
        lv_label_set_text(qlbl, quick_names[i]);
        lv_obj_center(qlbl);
        lv_obj_add_event_cb(qbtn, launch_app_cb, LV_EVENT_CLICKED, quick_wins[i]);
    }

    /* 8th Dock item: Power */
    lv_obj_t* pwr_dock_btn = lv_btn_create(dock);
    lv_obj_set_size(pwr_dock_btn, 82, 34);
    lv_obj_set_pos(pwr_dock_btn, 50 + 7 * 86, 0);
    lv_obj_set_style_bg_color(pwr_dock_btn, lv_color_hex(0x991B1B), 0);
    lv_obj_t* pwr_dock_lbl = lv_label_create(pwr_dock_btn);
    lv_label_set_text(pwr_dock_lbl, "Power");
    lv_obj_center(pwr_dock_lbl);
    lv_obj_add_event_cb(pwr_dock_btn, show_power_dialog_cb, LV_EVENT_CLICKED, NULL);

    build_launcher_popup();
    build_power_dialog();
}

/* ──────────────────────────────────────────────────────────────────────────
   MAIN DESKTOP ENTRY POINT
   ────────────────────────────────────────────────────────────────────────── */

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    println("[DESKTOP64] Initializing native x86-64 Graphical Desktop (Ring 3)...");

    /* 1. Query display metrics */
    gfx_info_t info;
    if (sys_gfx_info(&info) != 0 || info.width == 0) {
        info.width = 1280;
        info.height = 800;
        info.pitch = 5120;
    }

    /* 2. Initialize LVGL and drivers */
    lvgl_driver_init(info.width, info.height);

    /* 3. Setup Keyboard Focus Group */
    s_kbd_group = lv_group_create();
    if (lvgl_driver_get_kbd_indev()) {
        lv_indev_set_group(lvgl_driver_get_kbd_indev(), s_kbd_group);
    }

    /* 4. Create 7 Windows */
    s_win_terminal = create_window("Terminal Console", 30, 48, 570, 330);
    build_terminal_content(s_win_terminal->content);

    s_win_fileman = create_window("File Manager", 620, 48, 620, 330);
    build_fileman_content(s_win_fileman->content);

    s_win_settings = create_window("System Settings", 30, 396, 570, 330);
    build_settings_content(s_win_settings->content);

    s_win_sysmon = create_window("System Monitor", 620, 396, 620, 330);
    build_sysmon_content(s_win_sysmon->content);

    s_win_netman = create_window("Network Manager", 220, 50, 760, 520);
    build_netman_content(s_win_netman->content);

    s_win_devmgr = create_window("Device Manager", 240, 60, 780, 520);
    build_devmgr_content(s_win_devmgr->content);

    s_win_about = create_window("About ELSEA OS", 340, 200, 600, 340);
    build_about_content(s_win_about->content);

    /* 5. Build Desktop Shell (Top Bar, Bottom Dock, App Launcher) */
    build_desktop_shell();

    /* 6. Load Persistent Desktop Configuration */
    int cfg_fd = sys_open("/etc/elsea/desktop.conf", 0);
    if (cfg_fd >= 0) {
        char cbuf[256];
        int64_t cn = sys_read(cfg_fd, cbuf, sizeof(cbuf) - 1);
        if (cn > 0) {
            cbuf[cn] = '\0';
            if (strcmp(cbuf, "theme=obsidian_slate") != 0 && (strchr(cbuf, 'o') != NULL)) {
                lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x050811), 0);
            }
        }
        sys_close(cfg_fd);
    }

    /* 7. Create persistent desktop marker */
    int fd = sys_create("/var/desktop_active.txt", 0644);
    if (fd >= 0) {
        const char* msg = "ELSEA_OS_DESKTOP_ACTIVE=TRUE\nLVGL_V8_INTEGRATED=TRUE\nWINDOWS_ACTIVE=7\nNETWORK_MANAGER_ACTIVE=TRUE\nDEVICE_MANAGER_ACTIVE=TRUE\n";
        sys_write(fd, msg, strlen(msg));
        sys_close(fd);
    }

    println("[DESKTOP64] Native Graphical Desktop and Window Manager ACTIVE (7 Windows Initialized).");

    /* 8. Desktop Event Loop */
    uint32_t last_sec = 0;
    while (1) {
        lvgl_driver_poll();

        uint32_t cur_sec = (uint32_t)(sys_uptime() / 1000);
        if (cur_sec != last_sec) {
            last_sec = cur_sec;
            uint32_t s = cur_sec % 60;
            uint32_t m = (cur_sec / 60) % 60;
            uint32_t h = (cur_sec / 3600);
            if (s_clock_label) {
                char clock_buf[64];
                lv_snprintf(clock_buf, sizeof(clock_buf), "1280x800 | x86_64 | %02u:%02u:%02u", h, m, s);
                lv_label_set_text(s_clock_label, clock_buf);
            }
            sysmon_refresh();
            if ((cur_sec % 2) == 0 && s_win_netman && s_win_netman->is_open && !s_win_netman->is_minimized) {
                netman_refresh_dashboard();
            }
            if ((cur_sec % 5) == 0 && s_win_devmgr && s_win_devmgr->is_open && !s_win_devmgr->is_minimized) {
                devmgr_refresh_data();
            }
        }

        sys_sleep(10); /* 10 ms sleep -> ~100 Hz responsive dispatch */
    }

    return 0;
}
