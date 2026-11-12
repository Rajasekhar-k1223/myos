#include "serial64.h"
#include "../cpu/cpu64.h"
#include <stdarg.h>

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

void serial64_print_hex_byte(uint8_t val) {
    const char hex_chars[] = "0123456789abcdef";
    serial64_putc(hex_chars[(val >> 4) & 0xF]);
    serial64_putc(hex_chars[val & 0xF]);
}

void serial64_print_mac(const uint8_t mac[6]) {
    if (!mac) return;
    for (int i = 0; i < 6; i++) {
        serial64_print_hex_byte(mac[i]);
        if (i < 5) serial64_putc(':');
    }
}

void serial64_print_ip(const uint8_t ip[4]) {
    if (!ip) return;
    for (int i = 0; i < 4; i++) {
        serial64_print_dec((uint64_t)ip[i]);
        if (i < 3) serial64_putc('.');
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
            } else if (*fmt == '0' && *(fmt + 1) == '2' && *(fmt + 2) == 'x') {
                fmt += 2;
                uint8_t b = (uint8_t)va_arg(args, unsigned int);
                serial64_print_hex_byte(b);
            } else if (*fmt == '0' && *(fmt + 1) == '2' && (*(fmt + 2) == 'u' || *(fmt + 2) == 'd')) {
                fmt += 2;
                uint64_t v = va_arg(args, uint64_t);
                if (v < 10) serial64_putc('0');
                serial64_print_dec(v);
            } else if (*fmt == '0' && *(fmt + 1) == '4' && *(fmt + 2) == 'x') {
                fmt += 2;
                uint16_t w = (uint16_t)va_arg(args, unsigned int);
                serial64_print_hex_byte((uint8_t)(w >> 8));
                serial64_print_hex_byte((uint8_t)(w & 0xFF));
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
