#ifndef ELSEA_X86_64_FBCONSOLE64_H
#define ELSEA_X86_64_FBCONSOLE64_H

#include <stdint.h>
#include <stddef.h>
#include "shared/boot_info.h"

void fbconsole64_init(const elsea_uefi_boot_info_t* bi);
void fbconsole64_clear(uint32_t bg_color);
void fbconsole64_putc(char c);
void fbconsole64_print(const char* s);
void fbconsole64_printf(const char* fmt, ...);
void fbconsole64_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void fbconsole64_draw_header(const char* title);
void fbconsole64_set_color(uint32_t fg, uint32_t bg);

#endif /* ELSEA_X86_64_FBCONSOLE64_H */
