#ifndef ELSEA_X86_64_CPUID64_H
#define ELSEA_X86_64_CPUID64_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    char vendor[13];
    uint32_t family;
    uint32_t model;
    uint32_t stepping;

    /* Features */
    bool has_fpu;
    bool has_cmov;
    bool has_mmx;
    bool has_sse;
    bool has_sse2;
    bool has_sse3;
    bool has_ssse3;
    bool has_sse4_1;
    bool has_sse4_2;
    bool has_avx;
    bool has_apic;
    bool has_x2apic;
    bool has_nx;
    bool has_1gb_pages;
    bool has_long_mode;
    bool has_rdrand;
    bool has_rdseed;
} cpu64_info_t;

void cpuid64_get_info(cpu64_info_t* info);
void cpuid64_print_summary(const cpu64_info_t* info);

#endif /* ELSEA_X86_64_CPUID64_H */

