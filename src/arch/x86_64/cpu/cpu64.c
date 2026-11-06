#include "cpu64.h"
#include "../drivers/serial64.h"

void cpu64_init_features(bool enable_nx) {
    /* 1. Configure CR0: Enable FPU (clear EM, set MP, set NE) */
    uint64_t cr0 = read_cr0();
    cr0 &= ~(1ULL << 2); /* Clear EM (Emulation) */
    cr0 |= (1ULL << 1);  /* Set MP (Monitor Coprocessor) */
    cr0 |= (1ULL << 5);  /* Set NE (Numeric Error) */
    write_cr0(cr0);

    /* Initialize x87 FPU state */
    __asm__ volatile ("fninit");

    /* 2. Configure CR4: Enable SSE (OSFXSR) and Unmasked SIMD Exceptions (OSXMMEXCPT) */
    uint64_t cr4 = read_cr4();
    cr4 |= (1ULL << 9);  /* OSFXSR */
    cr4 |= (1ULL << 10); /* OSXMMEXCPT */
    write_cr4(cr4);

    /* 3. Enable NX (No-Execute) bit in IA32_EFER MSR (0xC0000080) if available */
    if (enable_nx) {
        uint64_t efer = rdmsr(0xC0000080);
        efer |= (1ULL << 11); /* NXE (No-Execute Enable) */
        wrmsr(0xC0000080, efer);
        serial64_print("[CPU] NX (No-Execute) page protection active in EFER\n");
    }

    serial64_print("[CPU] x87 FPU & SSE 128-bit extensions initialized\n");
}

