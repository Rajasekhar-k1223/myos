#ifndef ELSEA_X86_64_NET_ENDIAN64_H
#define ELSEA_X86_64_NET_ENDIAN64_H

#include <stdint.h>

static inline uint16_t htons(uint16_t val) {
    return __builtin_bswap16(val);
}

static inline uint16_t ntohs(uint16_t val) {
    return __builtin_bswap16(val);
}

static inline uint32_t htonl(uint32_t val) {
    return __builtin_bswap32(val);
}

static inline uint32_t ntohl(uint32_t val) {
    return __builtin_bswap32(val);
}

#endif /* ELSEA_X86_64_NET_ENDIAN64_H */
