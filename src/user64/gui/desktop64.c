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

/* 5 Application Windows */
static elsea_window_t* s_win_terminal = NULL;
static elsea_window_t* s_win_fileman  = NULL;
static elsea_window_t* s_win_settings = NULL;
static elsea_window_t* s_win_sysmon   = NULL;
static elsea_window_t* s_win_about    = NULL;

/* Keyboard group */
static lv_group_t* s_kbd_group = NULL;

/* Forward declarations */
static void build_terminal_content(lv_obj_t* parent);
static void build_fileman_content(lv_obj_t* parent);
static void build_settings_content(lv_obj_t* parent);
static void build_sysmon_content(lv_obj_t* parent);
static void build_about_content(lv_obj_t* parent);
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

static void build_launcher_popup(void) {
    s_launcher_popup = lv_obj_create(lv_scr_act());
    lv_obj_set_size(s_launcher_popup, 260, 270);
    lv_obj_set_pos(s_launcher_popup, 8, 800 - 48 - 280);
    lv_obj_set_style_bg_color(s_launcher_popup, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(s_launcher_popup, lv_color_hex(0x3B82F6), 0);
    lv_obj_set_style_border_width(s_launcher_popup, 1, 0);
    lv_obj_set_style_radius(s_launcher_popup, 8, 0);
    lv_obj_add_flag(s_launcher_popup, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* l_lbl = lv_label_create(s_launcher_popup);
    lv_label_set_text(l_lbl, "ELSEA OS Applications");
    lv_obj_set_style_text_color(l_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(l_lbl, LV_ALIGN_TOP_MID, 0, 4);

    const char* apps[] = {"Terminal (Console)", "File Manager (EXT2)", "System Settings", "System Monitor", "About ELSEA OS"};
    elsea_window_t* wins[] = {s_win_terminal, s_win_fileman, s_win_settings, s_win_sysmon, s_win_about};

    for (int i = 0; i < 5; i++) {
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

    /* Clock & system metrics */
    s_clock_label = lv_label_create(top_bar);
    lv_label_set_text(s_clock_label, "1280x800 | x86_64 | 00:00:00");
    lv_obj_set_style_text_color(s_clock_label, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(s_clock_label, LV_ALIGN_RIGHT_MID, 0, 0);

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

    /* Dock Quick-launch icons for all 5 windows */
    const char* quick_names[] = {"Terminal", "Files", "Settings", "SysMon", "About"};
    elsea_window_t* quick_wins[] = {s_win_terminal, s_win_fileman, s_win_settings, s_win_sysmon, s_win_about};

    for (int i = 0; i < 5; i++) {
        lv_obj_t* qbtn = lv_btn_create(dock);
        lv_obj_set_size(qbtn, 96, 34);
        lv_obj_set_pos(qbtn, 54 + i * 104, 0);
        lv_obj_set_style_bg_color(qbtn, lv_color_hex(0x1E293B), 0);
        lv_obj_t* qlbl = lv_label_create(qbtn);
        lv_label_set_text(qlbl, quick_names[i]);
        lv_obj_center(qlbl);
        lv_obj_add_event_cb(qbtn, launch_app_cb, LV_EVENT_CLICKED, quick_wins[i]);
    }

    build_launcher_popup();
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

    /* 4. Create 5 Windows */
    s_win_terminal = create_window("Terminal Console", 30, 48, 570, 330);
    build_terminal_content(s_win_terminal->content);

    s_win_fileman = create_window("File Manager", 620, 48, 620, 330);
    build_fileman_content(s_win_fileman->content);

    s_win_settings = create_window("System Settings", 30, 396, 570, 330);
    build_settings_content(s_win_settings->content);

    s_win_sysmon = create_window("System Monitor", 620, 396, 620, 330);
    build_sysmon_content(s_win_sysmon->content);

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
        const char* msg = "ELSEA_OS_DESKTOP_ACTIVE=TRUE\nLVGL_V8_INTEGRATED=TRUE\nWINDOWS_ACTIVE=5\n";
        sys_write(fd, msg, strlen(msg));
        sys_close(fd);
    }

    println("[DESKTOP64] Native Graphical Desktop and Window Manager ACTIVE (5 Windows Initialized).");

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
        }

        sys_sleep(10); /* 10 ms sleep -> ~100 Hz responsive dispatch */
    }

    return 0;
}
