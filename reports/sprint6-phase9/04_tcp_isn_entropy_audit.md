# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Document 04: TCP Initial Sequence Number (ISN) & Entropy Subsystem Audit

### 1. Audit of Baseline ISN Implementation
In the Phase 8 baseline, `src/arch/x86_64/net/tcp64.c` generated Initial Sequence Numbers via:
```c
static uint32_t tcp_generate_isn(uint16_t lport, uint16_t rport) {
    uint64_t ticks = scheduler64_get_ticks();
    return (uint32_t)(ticks * 250000 + ((uint32_t)lport << 16) + rport + 0x454c5341);
}
```

#### Fatal Weaknesses Identified:
1. **Linear Predictability**: Sequence numbers advance monotonically by a constant slope of 250,000 per 10 ms timer tick.
2. **Deterministic Offset**: The constant `0x454c5341` ("ELSA") is static and hardcoded in the kernel binary.
3. **Reboot Identical State**: Because system uptime starts at 0 on every boot, connection ISNs generated following boot reproduce the exact same sequence across machine reboots.
4. **Zero Entropy**: No unpredictable, cryptographically strong randomness is mixed into the sequence number.
5. **Vulnerability to Attacks**: An off-path attacker observing a single TCP connection from ELSEA OS can easily extrapolate current system ticks, calculate the ISN of concurrent or future connections, and inject rogue `RST` packets to terminate connections, or inject malicious payloads (RFC 4987 / RFC 9293).

### 2. RFC 6528 / RFC 9293 Security Requirements
RFC 6528 (incorporated into RFC 9293 Section 3.4.1) mandates:
$$ISN = M + F(\text{local\_ip}, \text{local\_port}, \text{remote\_ip}, \text{remote\_port}, \text{secret\_key})$$
Where:
- $M$ is a monotonic clock advancing at a constant frequency (e.g., 250 kHz or every 4 microseconds).
- $F$ is a cryptographically secure pseudo-random function (PRF), such as SipHash-2-4 or HMAC-MD5/SHA256, keyed by a secret 128-bit key.
- $\text{secret\_key}$ must be chosen at system boot time from a trustworthy, high-entropy source, protected against unauthorized access, and refreshed periodically or on boot.

### 3. Hardware Entropy Availability on x86-64
1. **Intel/AMD Hardware Random Number Generator**:
   - `RDRAND`: Supported by Intel Ivy Bridge (2012+) and AMD Zen (2017+). Delivers cryptographically secure random bits processed through an on-die SP800-90A AES-CTR DRBG seeded by thermal noise.
     - Detected via CPUID Leaf 1, `ecx & (1 << 30)`.
   - `RDSEED`: Supported by Intel Broadwell (2014+) and AMD Zen (2017+). Delivers direct physical entropy matching NIST SP 800-90B standards.
     - Detected via CPUID Leaf 7, Subleaf 0, `ebx & (1 << 18)`.
2. **CPU Hardware Timers & Jitter**:
   - `rdtsc`: High-precision Time-Stamp Counter instruction capturing CPU cycle counts at gigahertz granularity.
   - Low-order bits of cycle timing during hardware interrupt servicing provide effective secondary entropy.
3. **Device Fingerprints**:
   - NIC physical MAC address (`net_device_t->mac_addr`).

### 4. Remediation Plan
1. Extend `cpuid64.c` to detect and validate `RDRAND` and `RDSEED`.
2. Implement a dedicated Kernel Cryptographic Entropy & PRNG subsystem (`crypto_prng64.c / .h`):
   - Securely read hardware entropy using assembly wrappers with retry loops (checking the Carry Flag `setc`).
   - Implement SipHash-2-4 as the RFC 6528 PRF function.
   - Maintain an entropy pool stirred with hardware RNG, `rdtsc` cycle jitter, system ticks, and device identifiers.
   - Spinlock-protect the PRNG state against multi-core/SMP concurrency.
3. Integrate the CSPRNG into `tcp64.c`'s `tcp_generate_isn()`.
4. Implement a deterministic test hook strictly for automated unit verification.
