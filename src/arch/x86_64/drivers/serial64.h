#ifndef ELSEA_X86_64_SERIAL64_H
#define ELSEA_X86_64_SERIAL64_H

#include <stdint.h>
#include <stddef.h>

#define COM1_PORT 0x3F8

void serial64_init(void);
void serial64_putc(char c);
void serial64_print(const char* s);
void serial64_print_hex(uint64_t val);
void serial64_print_hex_byte(uint8_t val);
void serial64_print_mac(const uint8_t mac[6]);
void serial64_print_ip(const uint8_t ip[4]);
void serial64_print_dec(uint64_t val);
void serial64_printf(const char* fmt, ...);

#endif /* ELSEA_X86_64_SERIAL64_H */

