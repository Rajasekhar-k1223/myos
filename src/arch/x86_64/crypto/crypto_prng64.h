#ifndef ELSEA_X86_64_CRYPTO_PRNG64_H
#define ELSEA_X86_64_CRYPTO_PRNG64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Initialize the kernel cryptographic pseudo-random number generator */
void     crypto_prng_init(void);

/* Check if hardware RNG (RDRAND / RDSEED) is validated and active */
bool     crypto_prng_has_hardware_rng(void);

/* Direct hardware random query (returns 1 on success, 0 on failure) */
int      crypto_prng_get_hardware_random64(uint64_t* out);

/* Generate 32-bit and 64-bit cryptographic pseudorandom numbers */
uint32_t crypto_prng_rand32(void);
uint64_t crypto_prng_rand64(void);

/* Fill a buffer with cryptographic random bytes */
void     crypto_prng_fill_bytes(void* buf, size_t len);

/* RFC 6528 / RFC 9293 Compliant TCP Initial Sequence Number (ISN) Generator */
uint32_t crypto_generate_isn(const uint8_t src_ip[4], uint16_t src_port,
                             const uint8_t dst_ip[4], uint16_t dst_port);

/* Deterministic test hooks (Gated exclusively for unit testing) */
void     crypto_prng_set_test_seed(uint32_t seed);
void     crypto_prng_disable_test_seed(void);

typedef enum {
    ENTROPY_SRC_UNINITIALIZED = 0,
    ENTROPY_SRC_HW_RDSEED = 1,
    ENTROPY_SRC_HW_RDRAND = 2,
    ENTROPY_SRC_SW_FALLBACK = 3
} entropy_source_tier_t;

/* Check active entropy source tier */
entropy_source_tier_t crypto_prng_get_entropy_tier(void);

/* Telemetry and status */
void     crypto_prng_get_status(bool* hw_available, uint64_t* reseed_count);

#endif /* ELSEA_X86_64_CRYPTO_PRNG64_H */
