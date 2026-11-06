#include "installer_engine.h"
#include "string.h"
#include "stdio.h"
#include <stdarg.h>

#define LOGGER_MAX_LINES 128
#define LOGGER_LINE_LEN  128

static char g_log_buffer[LOGGER_MAX_LINES][LOGGER_LINE_LEN];
static int  g_log_count = 0;
static int  g_log_head  = 0;

extern void com1_print(const char* s);

void installer_logger_init(void) {
    g_log_count = 0;
    g_log_head  = 0;
    memset(g_log_buffer, 0, sizeof(g_log_buffer));
}

void installer_logger_clear(void) {
    installer_logger_init();
}

int installer_logger_get_count(void) {
    return g_log_count;
}

int installer_logger_get_line(int line_idx, char* out_buf, size_t max_len) {
    if (!out_buf || max_len == 0 || line_idx < 0 || line_idx >= g_log_count) {
        return -1;
    }

    int real_idx;
    if (g_log_count < LOGGER_MAX_LINES) {
        real_idx = line_idx;
    } else {
        real_idx = (g_log_head + line_idx) % LOGGER_MAX_LINES;
    }

    strncpy(out_buf, g_log_buffer[real_idx], max_len - 1);
    out_buf[max_len - 1] = '\0';
    return 0;
}

static void sanitize_sensitive_content(char* str) {
    if (!str) return;

    /* Redact any accidental password / secret patterns */
    const char* patterns[] = { "password=", "passwd=", "pwd=", "secret=", "pw=" };
    for (size_t p = 0; p < sizeof(patterns) / sizeof(patterns[0]); p++) {
        char* hit = strstr(str, patterns[p]);
        if (hit) {
            char* val = hit + strlen(patterns[p]);
            while (*val && *val != ' ' && *val != '\n') {
                *val = '*';
                val++;
            }
        }
    }
}

void installer_log(const char* fmt, ...) {
    if (!fmt) return;

    char temp[LOGGER_LINE_LEN];
    va_list args;
    va_start(args, fmt);
    vsnprintf(temp, sizeof(temp), fmt, args);
    va_end(args);

    sanitize_sensitive_content(temp);

    int slot;
    if (g_log_count < LOGGER_MAX_LINES) {
        slot = g_log_count;
        g_log_count++;
    } else {
        slot = g_log_head;
        g_log_head = (g_log_head + 1) % LOGGER_MAX_LINES;
    }

    strncpy(g_log_buffer[slot], temp, LOGGER_LINE_LEN - 1);
    g_log_buffer[slot][LOGGER_LINE_LEN - 1] = '\0';

    /* Mirror log line to COM1 serial for debugging and test automation */
    com1_print(temp);
    com1_print("\n");
}

#include "io.h"
#include "mouse.h"

static int parse_simple_int(const char** p) {
    while (**p == ' ' || **p == '\t') (*p)++;
    int sign = 1;
    if (**p == '-') { sign = -1; (*p)++; }
    int v = 0;
    while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; }
    return v * sign;
}

void serial_poll_input(void) {
    while (inb(0x3F8 + 5) & 1) {
        char c = (char)inb(0x3F8);
        static char s_cmdbuf[64];
        static int s_cmdlen = 0;
        if (c == '\n' || c == '\r') {
            if (s_cmdlen > 0) {
                s_cmdbuf[s_cmdlen] = '\0';
                if (s_cmdbuf[0] == 'M') {
                    const char* p = s_cmdbuf + 1;
                    int x = parse_simple_int(&p);
                    int y = parse_simple_int(&p);
                    int b = parse_simple_int(&p);
                    mouse_set_state(x, y, (uint8_t)b);
                } else if (s_cmdbuf[0] == 'G') {
                    const char* p = s_cmdbuf + 1;
                    int target = parse_simple_int(&p);
                    extern void installer_goto_step(int);
                    installer_goto_step(target);
                }
                s_cmdlen = 0;
            }
        } else if (s_cmdlen < (int)sizeof(s_cmdbuf) - 1) {
            s_cmdbuf[s_cmdlen++] = c;
        }
    }
}

