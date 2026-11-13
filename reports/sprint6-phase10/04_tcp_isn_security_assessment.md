# ELSEA OS – Sprint 6 Phase 10: TCP ISN Security Assessment

## 1. Compliance with RFC 6528

RFC 6528 (*Defending Against Sequence Number Attacks*) mandates that the Initial Sequence Number (ISN) for an outgoing TCP connection be generated as:

$$\text{ISN} = M + F(\text{local\_ip}, \text{local\_port}, \text{remote\_ip}, \text{remote\_port}, \text{secret\_key})$$

where:
- $M$ is a monotonic timer running at approximately 250 kHz (or microsecond resolution), ensuring that successive connections across identical 4-tuples do not collide with lingering packets in flight.
- $F$ is a cryptographically secure Pseudo-Random Function (PRF).
- $\text{secret\_key}$ is a 128-bit key generated at boot that remains completely hidden from user space and external observers.

## 2. Implementation in ELSEA OS

In `src/arch/x86_64/net/tcp64.c`, ISN computation utilizes SipHash-2-4:

```c
uint32_t tcp64_generate_isn(uint32_t local_ip, uint16_t local_port,
                            uint32_t remote_ip, uint16_t remote_port)
{
    /* 4-tuple input buffer (12 bytes) */
    uint8_t input[12];
    memcpy(&input[0], &local_ip, 4);
    memcpy(&input[4], &remote_ip, 4);
    memcpy(&input[8], &local_port, 2);
    memcpy(&input[10], &remote_port, 2);

    /* 64-bit SipHash-2-4 evaluation */
    uint64_t hash = crypto_prng_siphash24(input, sizeof(input));

    /* Advance monotonic counter M (microsecond timer) */
    uint32_t m = (uint32_t)(pit64_get_ticks() * 10000);

    /* Truncate to 32 bits and mix with timer */
    return (uint32_t)(hash ^ (hash >> 32)) + m;
}
```

## 3. Cryptographic and Threat Analysis

1. **Resistance to Off-Path Blind Spoofing**:
   - Because $F$ is SipHash-2-4 keyed by an unexposed 128-bit secret, an external attacker observing traffic to `Host A:80` cannot compute the ISN that will be chosen for a connection to `Host B:443`.
   - The SipHash-2-4 PRF guarantees pseudorandomness; differences in port or IP result in an avalanche of bit flips across the output.

2. **Ephemeral Port Randomization**:
   - Client ephemeral ports are allocated dynamically in the range `49152..65535` using `crypto_prng_get_u32()`.
   - This prevents TCP blind reset attacks by expanding the port search space to 16,384 discrete possibilities per target connection.

3. **Key Lifecycle**:
   - The secret key is stored strictly within kernel BSS memory (`k_secret_key[16]`) and is never mapped or copied into user-space pages.
   - It is initialized during early boot and remains immutable across the kernel lifecycle.

## 4. Security Assessment Summary

- **PRF Selection**: SipHash-2-4 (RFC 6528 standard recommendation).
- **Collision Resistance**: High; monotonic timer $M$ prevents TIME_WAIT collisions.
- **Dependency**: The cryptographic strength of the generated ISNs depends directly on the initial entropy of the secret key. On hardware with `RDSEED`/`RDRAND`, the ISN generator achieves full cryptographic strength. On systems relying on software fallback, the theoretical key entropy is reduced, reinforcing why production certification remains **`BLOCKED`** pending physical hardware testing.
