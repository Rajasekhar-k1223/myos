#include "cpuid64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include <string.h>

static inline void cpuid(uint32_t leaf, uint32_t* eax, uint32_t* ebx, uint32_t* ecx, uint32_t* edx) {
    __asm__ volatile ("cpuid"
                      : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
                      : "a"(leaf), "c"(0));
}

void cpuid64_get_info(cpu64_info_t* info) {
    if (!info) return;
    memset(info, 0, sizeof(*info));

    uint32_t eax, ebx, ecx, edx;

    /* Leaf 0: Vendor String */
    cpuid(0, &eax, &ebx, &ecx, &edx);
    *(uint32_t*)&info->vendor[0] = ebx;
    *(uint32_t*)&info->vendor[4] = edx;
    *(uint32_t*)&info->vendor[8] = ecx;
    info->vendor[12] = '\0';

    /* Leaf 1: Family, Model, Stepping, Features */
    cpuid(1, &eax, &ebx, &ecx, &edx);
    info->stepping = eax & 0xF;
    info->model    = (eax >> 4) & 0xF;
    info->family   = (eax >> 8) & 0xF;
    if (info->family == 15) {
        info->family += (eax >> 20) & 0xFF;
    }
    if (info->family >= 6) {
        info->model += ((eax >> 16) & 0xF) << 4;
    }

    info->has_fpu    = (edx & (1 << 0))  != 0;
    info->has_apic   = (edx & (1 << 9))  != 0;
    info->has_cmov   = (edx & (1 << 15)) != 0;
    info->has_mmx    = (edx & (1 << 23)) != 0;
    info->has_sse    = (edx & (1 << 25)) != 0;
    info->has_sse2   = (edx & (1 << 26)) != 0;

    info->has_sse3   = (ecx & (1 << 0))  != 0;
    info->has_ssse3  = (ecx & (1 << 9))  != 0;
    info->has_sse4_1 = (ecx & (1 << 19)) != 0;
    info->has_sse4_2 = (ecx & (1 << 20)) != 0;
    info->has_x2apic = (ecx & (1 << 21)) != 0;
    info->has_avx    = (ecx & (1 << 28)) != 0;
    info->has_rdrand = (ecx & (1 << 30)) != 0;

    /* Leaf 7: Structured Extended Features (subleaf 0) */
    cpuid(0, &eax, &ebx, &ecx, &edx);
    if (eax >= 7) {
        cpuid(7, &eax, &ebx, &ecx, &edx);
        info->has_rdseed = (ebx & (1 << 18)) != 0;
    }

    /* Extended Leaf 0x80000000 */
    cpuid(0x80000000, &eax, &ebx, &ecx, &edx);
    uint32_t max_ext = eax;

    if (max_ext >= 0x80000001) {
        cpuid(0x80000001, &eax, &ebx, &ecx, &edx);
        info->has_nx        = (edx & (1 << 20)) != 0;
        info->has_1gb_pages = (edx & (1 << 26)) != 0;
        info->has_long_mode = (edx & (1 << 29)) != 0;
    }
}

void cpuid64_print_summary(const cpu64_info_t* info) {
    if (!info) return;

    serial64_printf("[CPU] Vendor: %s, Family: %d, Model: %d, Stepping: %d\n",
                    info->vendor, info->family, info->model, info->stepping);
    serial64_printf("[CPU] Features: %s %s %s %s %s %s %s %s %s %s %s\n",
                    info->has_cmov ? "CMOV" : "",
                    info->has_fpu  ? "FPU"  : "",
                    info->has_sse  ? "SSE"  : "",
                    info->has_sse2 ? "SSE2" : "",
                    info->has_sse3 ? "SSE3" : "",
                    info->has_sse4_2 ? "SSE4.2" : "",
                    info->has_avx  ? "AVX"  : "",
                    info->has_rdrand ? "RDRAND" : "",
                    info->has_rdseed ? "RDSEED" : "",
                    info->has_nx   ? "NX"   : "",
                    info->has_long_mode ? "LM" : "");

    fbconsole64_printf("CPU: %s (Fam %d, Mod %d, Step %d) | LM: %s, NX: %s, SSE: %s\n",
                       info->vendor, info->family, info->model, info->stepping,
                       info->has_long_mode ? "YES" : "NO",
                       info->has_nx ? "YES" : "NO",
                       info->has_sse2 ? "YES" : "NO");
}

