#include "crypto_prng64.h"
#include "../cpu/cpuid64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include "../net/net_device.h"
#include <string.h>

#define ROTL64(x, b) (((x) << (b)) | ((x) >> (64 - (b))))

#define SIPROUND do { \
    v0 += v1; v1 = ROTL64(v1, 13); v1 ^= v0; v0 = ROTL64(v0, 32); \
    v2 += v3; v3 = ROTL64(v3, 16); v3 ^= v2; \
    v0 += v3; v3 = ROTL64(v3, 21); v3 ^= v0; \
    v2 += v1; v1 = ROTL64(v1, 17); v1 ^= v2; v2 = ROTL64(v2, 32); \
} while (0)

static spinlock64_t s_crypto_lock = {0};
static bool         s_hw_rdrand_supported = false;
static bool         s_hw_rdseed_supported = false;
static entropy_source_tier_t s_entropy_tier = ENTROPY_SRC_UNINITIALIZED;
static uint64_t     s_reseed_count = 0;

/* SipHash-2-4 128-bit Secret Key for RFC 6528 ISN Generation */
static uint64_t     s_isn_secret_k0 = 0;
static uint64_t     s_isn_secret_k1 = 0;

/* 256-bit Cryptographic Entropy Pool (Xoshiro256** / ChaCha inspired) */
static uint64_t     s_pool[4] = {0};

/* Deterministic Test Mode Hook */
static bool         s_test_mode_active = false;
static uint32_t     s_test_lfsr = 0x12345678;

/* Inline Assembly CPU Instructions */
static inline int rdrand64_step(uint64_t* val) {
    unsigned char ok;
    __asm__ volatile("rdrand %0; setc %1" : "=r"(*val), "=qm"(ok));
    return (int)ok;
}

static inline int rdseed64_step(uint64_t* val) {
    unsigned char ok;
    __asm__ volatile("rdseed %0; setc %1" : "=r"(*val), "=qm"(ok));
    return (int)ok;
}

static inline uint64_t read_tsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

bool crypto_prng_has_hardware_rng(void) {
    return s_hw_rdrand_supported || s_hw_rdseed_supported;
}

entropy_source_tier_t crypto_prng_get_entropy_tier(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);
    entropy_source_tier_t tier = s_entropy_tier;
    spinlock64_release_irqrestore(&s_crypto_lock, flags);
    return tier;
}

int crypto_prng_get_hardware_random64(uint64_t* out) {
    if (!out) return 0;
    if (s_hw_rdseed_supported) {
        for (int i = 0; i < 16; i++) {
            if (rdseed64_step(out)) return 1;
            __asm__ volatile("pause");
        }
    }
    if (s_hw_rdrand_supported) {
        for (int i = 0; i < 16; i++) {
            if (rdrand64_step(out)) return 1;
            __asm__ volatile("pause");
        }
    }
    return 0;
}

/* SipHash-2-4 implementation */
static uint64_t siphash24(const void* in, size_t inlen, uint64_t k0, uint64_t k1) {
    uint64_t v0 = 0x736f6d6570736575ULL ^ k0;
    uint64_t v1 = 0x646f72616e646f6dULL ^ k1;
    uint64_t v2 = 0x6c7967656e657261ULL ^ k0;
    uint64_t v3 = 0x7465646279746573ULL ^ k1;

    const uint8_t* p = (const uint8_t*)in;
    const uint8_t* end = p + (inlen & ~7);
    while (p < end) {
        uint64_t m;
        memcpy(&m, p, 8);
        v3 ^= m;
        SIPROUND;
        SIPROUND;
        v0 ^= m;
        p += 8;
    }

    uint64_t b = ((uint64_t)inlen) << 56;
    int left = inlen & 7;
    for (int i = 0; i < left; i++) {
        b |= ((uint64_t)p[i]) << (i * 8);
    }

    v3 ^= b;
    SIPROUND;
    SIPROUND;
    v0 ^= b;

    v2 ^= 0xff;
    SIPROUND;
    SIPROUND;
    SIPROUND;
    SIPROUND;

    return (v0 ^ v1) ^ (v2 ^ v3);
}

/* Stir entropy pool with available noise */
static void crypto_stir_pool_locked(void) {
    uint64_t hw_val = 0;
    int has_hw = crypto_prng_get_hardware_random64(&hw_val);
    uint64_t tsc = read_tsc();
    uint64_t ticks = scheduler64_get_ticks();

    s_pool[0] ^= tsc;
    s_pool[1] ^= (hw_val ? hw_val : (tsc * 0x9e3779b97f4a7c15ULL));
    s_pool[2] ^= (ticks << 32) | (has_hw ? (hw_val >> 32) : 0x517cc1b727220a95ULL);
    s_pool[3] += (s_pool[0] ^ s_pool[1]) + s_reseed_count++;
}

void crypto_prng_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);

    /* Detect hardware CPU features */
    cpu64_info_t cpu_info;
    cpuid64_get_info(&cpu_info);
    s_hw_rdrand_supported = cpu_info.has_rdrand;
    s_hw_rdseed_supported = cpu_info.has_rdseed;

    /* Harvest initial seed from all available entropy sources */
    uint64_t hw_rand[4] = {0};
    for (int i = 0; i < 4; i++) {
        if (!crypto_prng_get_hardware_random64(&hw_rand[i])) {
            hw_rand[i] = read_tsc() ^ ((uint64_t)scheduler64_get_ticks() << (i * 16));
        }
    }

    /* Mix network device MAC address into entropy pool */
    net_device_t* dev = net_device_get_default();
    uint64_t mac_mix = 0;
    if (dev) {
        memcpy(&mac_mix, dev->mac_addr, 6);
    }

    s_pool[0] = hw_rand[0] ^ mac_mix ^ 0x6a09e667f3bcc908ULL;
    s_pool[1] = hw_rand[1] ^ read_tsc() ^ 0xbb67ae8584caa73bULL;
    s_pool[2] = hw_rand[2] ^ (uint64_t)(uintptr_t)&s_crypto_lock ^ 0x3c6ef372fe94f82bULL;
    s_pool[3] = hw_rand[3] ^ 0xa54ff53a5f1d36f1ULL;

    /* Initialize 128-bit RFC 6528 ISN secret key */
    s_isn_secret_k0 = s_pool[0] ^ s_pool[2];
    s_isn_secret_k1 = s_pool[1] ^ s_pool[3];

    uint64_t hw_test = 0;
    if (s_hw_rdseed_supported && crypto_prng_get_hardware_random64(&hw_test)) {
        s_entropy_tier = ENTROPY_SRC_HW_RDSEED;
    } else if (s_hw_rdrand_supported && crypto_prng_get_hardware_random64(&hw_test)) {
        s_entropy_tier = ENTROPY_SRC_HW_RDRAND;
    } else {
        s_entropy_tier = ENTROPY_SRC_SW_FALLBACK;
    }

    spinlock64_release_irqrestore(&s_crypto_lock, flags);

    serial64_printf("[CRYPTO-PRNG] Initialized cryptographic PRNG subsystem\n");
    serial64_printf("[CRYPTO-PRNG] Hardware RNG: RDRAND=%s, RDSEED=%s\n",
                    s_hw_rdrand_supported ? "YES" : "NO",
                    s_hw_rdseed_supported ? "YES" : "NO");
    if (s_entropy_tier == ENTROPY_SRC_HW_RDSEED) {
        serial64_printf("[CRYPTO-PRNG] Entropy Source: HARDWARE_TRNG (Intel/AMD RDSEED)\n");
    } else if (s_entropy_tier == ENTROPY_SRC_HW_RDRAND) {
        serial64_printf("[CRYPTO-PRNG] Entropy Source: HARDWARE_DRNG (Intel/AMD RDRAND)\n");
    } else {
        serial64_printf("[CRYPTO-PRNG] Entropy Source: SOFTWARE_FALLBACK (RDTSC/MAC/Ticks - NOT Production Safe)\n");
    }
    serial64_printf("[CRYPTO-PRNG] RFC 6528 ISN Secret Key initialized successfully\n");
}

/* Xoshiro256** generator */
uint64_t crypto_prng_rand64(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);

    if (s_test_mode_active) {
        /* Galois LFSR for deterministic unit tests */
        s_test_lfsr = (s_test_lfsr >> 1) ^ (-(s_test_lfsr & 1u) & 0xd0000001u);
        uint64_t res = ((uint64_t)s_test_lfsr << 32) | s_test_lfsr;
        spinlock64_release_irqrestore(&s_crypto_lock, flags);
        return res;
    }

    /* Stir pool with current jitter */
    crypto_stir_pool_locked();

    const uint64_t result = ROTL64(s_pool[1] * 5, 7) * 9;
    const uint64_t t = s_pool[1] << 17;

    s_pool[2] ^= s_pool[0];
    s_pool[3] ^= s_pool[1];
    s_pool[1] ^= s_pool[2];
    s_pool[0] ^= s_pool[3];

    s_pool[2] ^= t;
    s_pool[3] = ROTL64(s_pool[3], 45);

    spinlock64_release_irqrestore(&s_crypto_lock, flags);
    return result;
}

uint32_t crypto_prng_rand32(void) {
    return (uint32_t)crypto_prng_rand64();
}

void crypto_prng_fill_bytes(void* buf, size_t len) {
    if (!buf || len == 0) return;
    uint8_t* p = (uint8_t*)buf;
    while (len >= 8) {
        uint64_t r = crypto_prng_rand64();
        memcpy(p, &r, 8);
        p += 8;
        len -= 8;
    }
    if (len > 0) {
        uint64_t r = crypto_prng_rand64();
        memcpy(p, &r, len);
    }
}

/* RFC 6528 / RFC 9293 Compliant ISN Generation:
 * ISN = M + F(local_ip, local_port, remote_ip, remote_port, secret_key)
 * M = monotonic timer advancing at ~250 kHz (4 microseconds per step)
 * F = SipHash-2-4 PRF
 */
uint32_t crypto_generate_isn(const uint8_t src_ip[4], uint16_t src_port,
                             const uint8_t dst_ip[4], uint16_t dst_port) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);

    if (s_test_mode_active) {
        s_test_lfsr = (s_test_lfsr >> 1) ^ (-(s_test_lfsr & 1u) & 0xd0000001u);
        uint32_t res = s_test_lfsr;
        spinlock64_release_irqrestore(&s_crypto_lock, flags);
        return res;
    }

    uint64_t k0 = s_isn_secret_k0;
    uint64_t k1 = s_isn_secret_k1;
    spinlock64_release_irqrestore(&s_crypto_lock, flags);

    /* Construct 12-byte connection 4-tuple */
    uint8_t tuple[12];
    if (src_ip) memcpy(&tuple[0], src_ip, 4);
    else memset(&tuple[0], 0, 4);
    tuple[4] = (uint8_t)(src_port >> 8);
    tuple[5] = (uint8_t)(src_port & 0xFF);

    if (dst_ip) memcpy(&tuple[6], dst_ip, 4);
    else memset(&tuple[6], 0, 4);
    tuple[10] = (uint8_t)(dst_port >> 8);
    tuple[11] = (uint8_t)(dst_port & 0xFF);

    uint64_t hash = siphash24(tuple, sizeof(tuple), k0, k1);

    /* Monotonic clock advancing at 250 kHz (RFC standard) */
    uint64_t ticks = scheduler64_get_ticks();
    uint32_t m = (uint32_t)(ticks * 250000);

    return (uint32_t)hash + m;
}

void crypto_prng_set_test_seed(uint32_t seed) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);
    s_test_mode_active = true;
    s_test_lfsr = seed ? seed : 0x12345678;
    spinlock64_release_irqrestore(&s_crypto_lock, flags);
}

void crypto_prng_disable_test_seed(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);
    s_test_mode_active = false;
    spinlock64_release_irqrestore(&s_crypto_lock, flags);
}

void crypto_prng_get_status(bool* hw_available, uint64_t* reseed_count) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_crypto_lock);
    if (hw_available) *hw_available = s_hw_rdrand_supported || s_hw_rdseed_supported;
    if (reseed_count) *reseed_count = s_reseed_count;
    spinlock64_release_irqrestore(&s_crypto_lock, flags);
}
