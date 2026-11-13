# ELSEA OS – Sprint 6 Phase 10: Entropy Source Audit & Resolution Report

## 1. Problem Statement & Threat Model

In TCP networking, Initial Sequence Numbers (ISNs) and ephemeral client port numbers must be unpredictable to prevent off-path connection hijacking, blind data injection, and reset attacks (RFC 6528). An attacker observing packet traffic or knowing system startup parameters must not be able to compute future sequence numbers.

In Phase 9, RFC 6528 SipHash-2-4 was introduced with a 128-bit secret key. However, the root seed for this key was derived in part from cycle counters (`__builtin_ia32_rdtsc()`), timer ticks, and MAC addresses when hardware random number instructions were absent.

### Threat Evaluation
- **Virtual Machines / Deterministic Emulators**: In default QEMU or container environments without hardware pass-through, CPU cycle counts (`rdtsc`) and timer interrupts often advance with high determinism.
- **Off-Path Sequence Prediction**: If an adversary knows the NIC MAC address and can approximate the boot timestamp to within a few thousand cycles, the search space for the 128-bit secret key drops catastrophically, reducing ISN security to trivial brute-force levels.
- **Regulatory / Security Standards Compliance**: No security evaluation body (FIPS 140-2/3, Common Criteria EAL4+) recognizes unconditioned cycle counter jitter or static hardware identifiers as an approved entropy source.

## 2. Technical Remediation in Phase 10

To address this transparently, the entropy architecture in `src/arch/x86_64/crypto/crypto_prng64.c` and `crypto_prng64.h` was overhauled with the following safeguards:

### A. Dynamic CPUID TRNG Discovery
Dynamic feature queries via CPUID leaf 1 (ECX bit 30 for `RDRAND`) and leaf 7 (EBX bit 18 for `RDSEED`) are executed during kernel initialization:

```c
typedef enum {
    ENTROPY_SRC_HW_RDSEED = 1,   /* True hardware TRNG (NIST SP 800-90B compliant) */
    ENTROPY_SRC_HW_RDRAND = 2,   /* Hardware DRBG seeded by TRNG (NIST SP 800-90A) */
    ENTROPY_SRC_SW_FALLBACK = 3  /* Cycle counter jitter & MAC (NOT production safe) */
} entropy_source_tier_t;
```

### B. Hardware Instruction Retry Loops with Pause
Per Intel/AMD architecture specifications, `rdrand` and `rdseed` may temporarily exhaust under high concurrent demand. A 16-iteration retry loop incorporating the x86 `pause` instruction was implemented:

```c
static bool hw_rdrand64(uint64_t *val) {
    for (int retry = 0; retry < 16; retry++) {
        uint64_t res;
        unsigned char ok;
        __asm__ volatile ("rdrand %0; setc %1" : "=r"(res), "=qm"(ok));
        if (ok) {
            *val = res;
            return true;
        }
        __asm__ volatile ("pause");
    }
    return false;
}
```

### C. Explicit Boot Banner Status
The kernel prints an unambiguous warning during boot:
- **With Hardware TRNG**: `[CRYPTO-PRNG] Entropy Source: HARDWARE_TRNG (Intel/AMD RDSEED)`
- **In Virtualized / Legacy Hardware**: `[CRYPTO-PRNG] Entropy Source: SOFTWARE_FALLBACK (RDTSC/MAC/Ticks - NOT Production Safe)`

## 3. Production Security Readiness Verdict

| Audit Item | Evaluation | Verdict |
| :--- | :--- | :--- |
| **QEMU `-cpu max` TRNG Detection** | CPUID leaf 7 detected `RDSEED`, CPUID leaf 1 detected `RDRAND`, Tier 1 active | `PASS` |
| **Standard QEMU CPU Detection** | Safely detected absence of TRNG; gracefully switched to Tier 3 fallback | `PASS` |
| **Transparent Logging** | Explicit non-production warning logged to serial console | `PASS` |
| **Production Security Gate** | Software fallback does not meet NIST SP 800-90A/B cryptographic entropy thresholds | **`BLOCKED`** |

> [!CAUTION]
> **Production Security Readiness: BLOCKED**
> Production deployment on physical hardware requires a CPU with verified `RDSEED` or `RDRAND` hardware support. Environments falling back to software cycle jitter must remain restricted to testing and development environments only.
