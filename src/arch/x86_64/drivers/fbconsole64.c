#include "fbconsole64.h"
#include "../../../font16.h"
#include <stdarg.h>

static uint32_t *g_fb_base = NULL;
static uint32_t  g_fb_width = 0;
static uint32_t  g_fb_height = 0;
static uint32_t  g_fb_stride = 0;
static uint32_t  g_fg_color = 0x00FFFFFF; /* White */
static uint32_t  g_bg_color = 0x000F172A; /* Dark Slate / Navy */

static uint32_t  g_cursor_x = 0;
static uint32_t  g_cursor_y = 0;
static uint32_t  g_margin_top = 40;
static uint32_t  g_margin_left = 16;
static uint32_t  g_cols = 0;
static uint32_t  g_rows = 0;

void fbconsole64_init(const elsea_uefi_boot_info_t* bi) {
    if (!bi || !bi->fb_base || bi->fb_width == 0 || bi->fb_height == 0) return;

    g_fb_base   = (uint32_t*)bi->fb_base;
    g_fb_width  = bi->fb_width;
    g_fb_height = bi->fb_height;
    g_fb_stride = bi->fb_pitch / 4;

    g_cols = (g_fb_width - g_margin_left * 2) / 8;
    g_rows = (g_fb_height - g_margin_top - 16) / 16;

    g_cursor_x = 0;
    g_cursor_y = 0;
}

void fbconsole64_set_color(uint32_t fg, uint32_t bg) {
    g_fg_color = fg;
    g_bg_color = bg;
}

void fbconsole64_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    if (!g_fb_base) return;
    for (uint32_t row = 0; row < h; row++) {
        uint32_t cy = y + row;
        if (cy >= g_fb_height) break;
        for (uint32_t col = 0; col < w; col++) {
            uint32_t cx = x + col;
            if (cx >= g_fb_width) break;
            g_fb_base[cy * g_fb_stride + cx] = color;
        }
    }
}

void fbconsole64_clear(uint32_t bg_color) {
    g_bg_color = bg_color;
    fbconsole64_draw_rect(0, 0, g_fb_width, g_fb_height, bg_color);
    g_cursor_x = 0;
    g_cursor_y = 0;
}

void fbconsole64_draw_header(const char* title) {
    if (!g_fb_base) return;
    /* Top title bar */
    fbconsole64_draw_rect(0, 0, g_fb_width, 32, 0x001E293B); /* Dark Slate bar */
    fbconsole64_draw_rect(0, 32, g_fb_width, 2, 0x000284C7); /* Cyan accent line */

    /* Render title string at (16, 8) */
    uint32_t old_x = g_cursor_x;
    uint32_t old_y = g_cursor_y;
    uint32_t old_fg = g_fg_color;
    uint32_t old_bg = g_bg_color;

    g_fg_color = 0x0038BDF8; /* Light cyan text */
    g_bg_color = 0x001E293B;

    uint32_t tx = 16;
    while (*title) {
        unsigned char c = (unsigned char)*title++;
        const unsigned char* glyph = font8x16[c];
        for (int py = 0; py < 16; py++) {
            unsigned char line = glyph[py];
            for (int px = 0; px < 8; px++) {
                uint32_t pixel = (line & (0x80 >> px)) ? g_fg_color : g_bg_color;
                g_fb_base[(8 + py) * g_fb_stride + (tx + px)] = pixel;
            }
        }
        tx += 8;
    }

    g_cursor_x = old_x;
    g_cursor_y = old_y;
    g_fg_color = old_fg;
    g_bg_color = old_bg;
}

static void fbconsole64_scroll(void) {
    if (!g_fb_base || g_rows <= 1) return;

    /* Move pixel rows up by 16 scanlines */
    uint32_t text_top = g_margin_top;
    uint32_t text_bottom = g_margin_top + g_rows * 16;

    for (uint32_t y = text_top; y < text_bottom - 16; y++) {
        uint32_t* dst = &g_fb_base[y * g_fb_stride + g_margin_left];
        uint32_t* src = &g_fb_base[(y + 16) * g_fb_stride + g_margin_left];
        uint32_t  len = g_cols * 8;
        for (uint32_t x = 0; x < len; x++) {
            dst[x] = src[x];
        }
    }

    /* Clear last text line */
    fbconsole64_draw_rect(g_margin_left, text_bottom - 16, g_cols * 8, 16, g_bg_color);
    g_cursor_y = g_rows - 1;
}

void fbconsole64_putc(char c) {
    if (!g_fb_base) return;

    if (c == '\n') {
        g_cursor_x = 0;
        g_cursor_y++;
        if (g_cursor_y >= g_rows) {
            fbconsole64_scroll();
        }
        return;
    }
    if (c == '\r') {
        g_cursor_x = 0;
        return;
    }
    if (c == '\t') {
        g_cursor_x = (g_cursor_x + 4) & ~3;
        if (g_cursor_x >= g_cols) {
            g_cursor_x = 0;
            g_cursor_y++;
            if (g_cursor_y >= g_rows) fbconsole64_scroll();
        }
        return;
    }

    unsigned char uc = (unsigned char)c;
    const unsigned char* glyph = font8x16[uc];

    uint32_t px_base = g_margin_left + g_cursor_x * 8;
    uint32_t py_base = g_margin_top + g_cursor_y * 16;

    for (int y = 0; y < 16; y++) {
        uint32_t cy = py_base + y;
        if (cy >= g_fb_height) break;
        unsigned char line = glyph[y];
        for (int x = 0; x < 8; x++) {
            uint32_t cx = px_base + x;
            if (cx >= g_fb_width) break;
            g_fb_base[cy * g_fb_stride + cx] = (line & (0x80 >> x)) ? g_fg_color : g_bg_color;
        }
    }

    g_cursor_x++;
    if (g_cursor_x >= g_cols) {
        g_cursor_x = 0;
        g_cursor_y++;
        if (g_cursor_y >= g_rows) {
            fbconsole64_scroll();
        }
    }
}

void fbconsole64_print(const char* s) {
    if (!s) return;
    while (*s) {
        fbconsole64_putc(*s++);
    }
}

static void fbconsole64_print_dec(uint64_t val) {
    char buf[32];
    int idx = 0;
    if (val == 0) {
        fbconsole64_putc('0');
        return;
    }
    while (val > 0) {
        buf[idx++] = '0' + (val % 10);
        val /= 10;
    }
    for (int i = idx - 1; i >= 0; i--) {
        fbconsole64_putc(buf[i]);
    }
}

static void fbconsole64_print_hex(uint64_t val) {
    const char hex_chars[] = "0123456789ABCDEF";
    fbconsole64_print("0x");
    for (int i = 60; i >= 0; i -= 4) {
        fbconsole64_putc(hex_chars[(val >> i) & 0xF]);
    }
}

void fbconsole64_printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            if (*fmt == 's') {
                const char* str = va_arg(args, const char*);
                fbconsole64_print(str ? str : "(null)");
            } else if (*fmt == 'd' || *fmt == 'u') {
                uint64_t v = va_arg(args, uint64_t);
                fbconsole64_print_dec(v);
            } else if (*fmt == 'x' || *fmt == 'p') {
                uint64_t v = va_arg(args, uint64_t);
                fbconsole64_print_hex(v);
            } else if (*fmt == 'c') {
                char c = (char)va_arg(args, int);
                fbconsole64_putc(c);
            } else if (*fmt == '%') {
                fbconsole64_putc('%');
            }
        } else {
            fbconsole64_putc(*fmt);
        }
        fmt++;
    }
    va_end(args);
}

