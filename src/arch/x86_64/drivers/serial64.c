#include "serial64.h"
#include <stdarg.h>

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

void serial64_init(void) {
    outb(COM1_PORT + 1, 0x00);    /* Disable interrupts */
    outb(COM1_PORT + 3, 0x80);    /* Enable DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x01);    /* Set divisor to 1 (115200 baud) */
    outb(COM1_PORT + 1, 0x00);
    outb(COM1_PORT + 3, 0x03);    /* 8 bits, no parity, one stop bit */
    outb(COM1_PORT + 2, 0xC7);    /* Enable FIFO, clear them */
    outb(COM1_PORT + 4, 0x0B);    /* IRQs enabled, RTS/DSR set */
}

void serial64_putc(char c) {
    while ((inb(COM1_PORT + 5) & 0x20) == 0);
    outb(COM1_PORT, (uint8_t)c);
}

void serial64_print(const char* s) {
    if (!s) return;
    while (*s) {
        if (*s == '\n') serial64_putc('\r');
        serial64_putc(*s++);
    }
}

void serial64_print_hex(uint64_t val) {
    const char hex_chars[] = "0123456789ABCDEF";
    serial64_print("0x");
    for (int i = 60; i >= 0; i -= 4) {
        serial64_putc(hex_chars[(val >> i) & 0xF]);
    }
}

void serial64_print_dec(uint64_t val) {
    char buf[32];
    int idx = 0;
    if (val == 0) {
        serial64_putc('0');
        return;
    }
    while (val > 0) {
        buf[idx++] = '0' + (val % 10);
        val /= 10;
    }
    for (int i = idx - 1; i >= 0; i--) {
        serial64_putc(buf[i]);
    }
}

void serial64_printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            if (*fmt == 's') {
                const char* str = va_arg(args, const char*);
                serial64_print(str ? str : "(null)");
            } else if (*fmt == 'd' || *fmt == 'u') {
                uint64_t v = va_arg(args, uint64_t);
                serial64_print_dec(v);
            } else if (*fmt == 'x' || *fmt == 'p') {
                uint64_t v = va_arg(args, uint64_t);
                serial64_print_hex(v);
            } else if (*fmt == 'c') {
                char c = (char)va_arg(args, int);
                serial64_putc(c);
            } else if (*fmt == '%') {
                serial64_putc('%');
            }
        } else {
            if (*fmt == '\n') serial64_putc('\r');
            serial64_putc(*fmt);
        }
        fmt++;
    }
    va_end(args);
}

