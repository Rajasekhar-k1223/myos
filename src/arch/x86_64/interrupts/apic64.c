#include "apic64.h"
#include "ioapic64.h"
#include "apic_timer64.h"
#include "../cpu/cpu64.h"
#include "../cpu/cpuid64.h"
#include "../memory/vmm64.h"
#include "../drivers/serial64.h"
#include "../drivers/acpi64.h"
#include <string.h>

static apic64_status_t s_apic_status;
static smp_topology_t  s_smp_topology;

uint32_t apic64_read(uint32_t reg) {
    if (!s_apic_status.virt_base) return 0;
    return *(volatile uint32_t*)(s_apic_status.virt_base + reg);
}

void apic64_write(uint32_t reg, uint32_t val) {
    if (!s_apic_status.virt_base) return;
    *(volatile uint32_t*)(s_apic_status.virt_base + reg) = val;
}

bool apic64_is_active(void) {
    return s_apic_status.enabled;
}

uint8_t apic64_get_id(void) {
    return s_apic_status.apic_id;
}

const apic64_status_t* apic64_get_status(void) {
    return &s_apic_status;
}

void apic64_eoi(void) {
    if (!s_apic_status.virt_base) return;
    apic64_write(APIC_REG_EOI, 0);
}

void apic64_handle_spurious(void) {
    s_apic_status.spurious_count++;
    /* Note: Per Intel SDM, DO NOT send EOI for spurious interrupt vector */
}

void apic64_handle_error(void) {
    s_apic_status.error_count++;
    apic64_write(APIC_REG_ESR, 0);
    uint32_t esr = apic64_read(APIC_REG_ESR);
    serial64_printf("[APIC64] Local APIC Error Interrupt caught! ESR: 0x%x (Count: %d)\n",
                    esr, s_apic_status.error_count);
    apic64_eoi();
}

int apic64_init(void) {
    memset(&s_apic_status, 0, sizeof(s_apic_status));

    /* 1. CPUID Detection */
    cpu64_info_t cpu_info;
    cpuid64_get_info(&cpu_info);
    s_apic_status.supported = cpu_info.has_apic;
    s_apic_status.x2apic_supported = cpu_info.has_x2apic;

    if (!s_apic_status.supported) {
        serial64_print("[APIC64] ERROR: Local APIC not supported by CPU!\n");
        return -1;
    }

    /* 2. Read IA32_APIC_BASE MSR (0x1B) */
    uint64_t apic_base_msr = rdmsr(IA32_APIC_BASE_MSR);
    s_apic_status.is_bsp = (apic_base_msr & APIC_BASE_BSP) != 0;
    uint64_t phys_base = apic_base_msr & APIC_BASE_ADDR_MASK;

    /* Verify with ACPI MADT if present */
    const acpi64_madt_info_t* madt = acpi64_get_madt_info();
    if (madt && madt->present && madt->local_apic_address != 0) {
        if (phys_base == 0) {
            phys_base = madt->local_apic_address;
        }
    }
    if (phys_base == 0) {
        phys_base = 0xFEE00000ULL; /* Default architectural base */
    }
    s_apic_status.phys_base = phys_base;

    /* Enable APIC in MSR if not already globally enabled */
    if ((apic_base_msr & APIC_BASE_GLOBAL_ENABLE) == 0) {
        apic_base_msr |= APIC_BASE_GLOBAL_ENABLE;
        wrmsr(IA32_APIC_BASE_MSR, apic_base_msr);
        serial64_print("[APIC64] Enabled APIC Global Enable bit in IA32_APIC_BASE MSR.\n");
    }

    /* 3. Map Local APIC MMIO (4 KiB, Uncacheable) */
    uint64_t virt_addr = 0;
    int map_res = vmm64_map_mmio(phys_base, 4096, VMM_MMIO_FLAG_UNCACHEABLE, &virt_addr);
    if (map_res != 0 || virt_addr == 0) {
        serial64_printf("[APIC64] ERROR: Failed to map APIC MMIO (phys 0x%x, code %d)\n",
                        phys_base, map_res);
        return -2;
    }
    s_apic_status.virt_base = virt_addr;

    /* 4. Query Hardware ID and Version */
    uint32_t raw_id = apic64_read(APIC_REG_ID);
    s_apic_status.apic_id = (uint8_t)((raw_id >> 24) & 0xFF);

    uint32_t raw_ver = apic64_read(APIC_REG_VER);
    s_apic_status.version = (uint8_t)(raw_ver & 0xFF);
    s_apic_status.max_lvt = (uint8_t)((raw_ver >> 16) & 0xFF);

    /* 5. Set Task Priority Register to 0 (accept all priority levels) */
    apic64_write(APIC_REG_TPR, 0);

    /* 6. Enable Software APIC and set Spurious Vector */
    /* Bit 8 = Software Enable (1), Bits 0-7 = Spurious Vector (0xFF) */
    apic64_write(APIC_REG_SPURIOUS, 0x100 | APIC_SPURIOUS_VECTOR);

    /* 7. Configure Error Vector and clear ESR */
    apic64_write(APIC_REG_LVT_ERROR, APIC_ERROR_VECTOR);
    apic64_write(APIC_REG_ESR, 0);
    apic64_write(APIC_REG_ESR, 0);

    /* 8. Mask other LVT registers until configured */
    apic64_write(APIC_REG_LVT_TIMER, 0x10000);   /* Masked */
    apic64_write(APIC_REG_LVT_LINT0, 0x10000);   /* Masked */
    apic64_write(APIC_REG_LVT_LINT1, 0x10000);   /* Masked */
    if (s_apic_status.max_lvt >= 4) {
        apic64_write(APIC_REG_LVT_PERF, 0x10000); /* Masked */
    }
    if (s_apic_status.max_lvt >= 5) {
        apic64_write(APIC_REG_LVT_THERMAL, 0x10000); /* Masked */
    }

    /* 9. Send initial EOI to clear pending state */
    apic64_eoi();

    s_apic_status.enabled = true;

    serial64_printf("[APIC64] Local APIC initialized: ID=%d, Ver=0x%x, MaxLVT=%d, Phys=0x%x, Virt=0x%x, BSP=%s\n",
                    s_apic_status.apic_id, s_apic_status.version, s_apic_status.max_lvt,
                    s_apic_status.phys_base, s_apic_status.virt_base,
                    s_apic_status.is_bsp ? "YES" : "NO");

    return 0;
}

void apic64_test(void) {
    serial64_print("[TEST-APIC] Running Local APIC Verification Suite...\n");

    /* Test 1: Active State & Mapped Virtual Base */
    if (s_apic_status.enabled && s_apic_status.virt_base != 0) {
        serial64_print("[TEST-APIC 1] PASS: Local APIC active with valid MMIO window\n");
    } else {
        serial64_print("[TEST-APIC 1] FAIL: Local APIC inactive or unmapped\n");
    }

    /* Test 2: Spurious Register Verification */
    uint32_t spur = apic64_read(APIC_REG_SPURIOUS);
    if ((spur & 0x100) && ((spur & 0xFF) == APIC_SPURIOUS_VECTOR)) {
        serial64_printf("[TEST-APIC 2] PASS: Spurious Register configured (0x%x, Vector 0x%x, Enabled)\n",
                        spur, spur & 0xFF);
    } else {
        serial64_printf("[TEST-APIC 2] FAIL: Invalid Spurious Register (0x%x)\n", spur);
    }

    /* Test 3: Task Priority Register */
    uint32_t tpr = apic64_read(APIC_REG_TPR);
    if ((tpr & 0xFF) == 0) {
        serial64_print("[TEST-APIC 3] PASS: TPR cleared to 0 (accepting all interrupts)\n");
    } else {
        serial64_printf("[TEST-APIC 3] FAIL: TPR non-zero (0x%x)\n", tpr);
    }

    /* Test 4: Error Vector Verification */
    uint32_t lvt_err = apic64_read(APIC_REG_LVT_ERROR);
    if ((lvt_err & 0xFF) == APIC_ERROR_VECTOR && (lvt_err & 0x10000) == 0) {
        serial64_printf("[TEST-APIC 4] PASS: LVT Error unmasked on vector 0x%x\n", APIC_ERROR_VECTOR);
    } else {
        serial64_printf("[TEST-APIC 4] FAIL: LVT Error configuration unexpected (0x%x)\n", lvt_err);
    }

    serial64_print("[TEST-APIC] Verification Complete.\n");
}

void smp64_init_topology(void) {
    memset(&s_smp_topology, 0, sizeof(s_smp_topology));
    uint8_t bsp_id = s_apic_status.apic_id;
    s_smp_topology.bsp_apic_id = bsp_id;

    const acpi64_madt_info_t* madt = acpi64_get_madt_info();
    if (madt && madt->present && madt->lapic_count > 0) {
        s_smp_topology.total_cores = madt->lapic_count;
        for (uint32_t i = 0; i < madt->lapic_count && i < APIC_MAX_CORES; i++) {
            s_smp_topology.cores[i].apic_id  = madt->lapics[i].apic_id;
            s_smp_topology.cores[i].acpi_uid = madt->lapics[i].acpi_processor_uid;
            s_smp_topology.cores[i].enabled  = (madt->lapics[i].flags & 1) != 0;
            s_smp_topology.cores[i].is_bsp   = (madt->lapics[i].apic_id == bsp_id);
            if (s_smp_topology.cores[i].enabled) {
                s_smp_topology.enabled_cores++;
            }
        }
    } else {
        s_smp_topology.total_cores = 1;
        s_smp_topology.enabled_cores = 1;
        s_smp_topology.cores[0].apic_id = bsp_id;
        s_smp_topology.cores[0].acpi_uid = 0;
        s_smp_topology.cores[0].enabled = true;
        s_smp_topology.cores[0].is_bsp = true;
    }

    serial64_printf("[SMP64] Topology initialized: %d cores detected (%d enabled, BSP APIC ID %d)\n",
                    s_smp_topology.total_cores, s_smp_topology.enabled_cores, s_smp_topology.bsp_apic_id);
}

const smp_topology_t* smp64_get_topology(void) {
    return &s_smp_topology;
}

void apic64_print_diagnostics(void) {
    const ioapic64_inventory_t* ioapic_inv = ioapic64_get_inventory();
    const apic_timer64_status_t* timer_st = apic_timer64_get_status();
    const acpi64_madt_info_t* madt = acpi64_get_madt_info();

    serial64_print("\nELSEA OS – Interrupt Controller Subsystem\n");
    serial64_print("=========================================\n");
    serial64_print("Architecture: x86_64\n");
    serial64_print("Local APIC:\n");
    serial64_printf("  State: %s\n", s_apic_status.enabled ? "ENABLED" : "DISABLED");
    serial64_print("  Mode: xAPIC (MMIO)\n");
    serial64_printf("  Base Address: 0x%x (Mapped to 0x%x)\n", s_apic_status.phys_base, s_apic_status.virt_base);
    serial64_printf("  APIC ID: %d (%s)\n", s_apic_status.apic_id, s_apic_status.is_bsp ? "BSP" : "AP");
    serial64_printf("  Version: 0x%x (Max LVT: %d)\n", s_apic_status.version, s_apic_status.max_lvt);
    serial64_printf("  Spurious Vector: 0x%x\n", APIC_SPURIOUS_VECTOR);
    serial64_printf("  Error Vector: 0x%x\n", APIC_ERROR_VECTOR);
    serial64_printf("  TPR: 0x%x\n\n", apic64_read(APIC_REG_TPR));

    serial64_print("IOAPIC:\n");
    serial64_printf("  Count: %d\n", ioapic_inv ? ioapic_inv->ioapic_count : 0);
    if (ioapic_inv) {
        for (uint32_t i = 0; i < ioapic_inv->ioapic_count; i++) {
            serial64_printf("  IOAPIC %d:\n", i);
            serial64_printf("    ID: %d\n", ioapic_inv->devices[i].id);
            serial64_printf("    Base Address: 0x%x (Mapped to 0x%x)\n",
                            ioapic_inv->devices[i].phys_base, ioapic_inv->devices[i].virt_base);
            serial64_printf("    GSI Base: %d\n", ioapic_inv->devices[i].gsi_base);
            serial64_printf("    Max Redirection Entries: %d\n", ioapic_inv->devices[i].max_redirections + 1);
            serial64_printf("    Version: 0x%x\n", ioapic_inv->devices[i].version);
        }
    }
    serial64_printf("  Interrupt Source Overrides: %d\n", madt ? madt->iso_count : 0);
    if (madt) {
        for (uint32_t i = 0; i < madt->iso_count; i++) {
            serial64_printf("    ISA IRQ %d -> GSI %d (Flags: 0x%x)\n",
                            madt->isos[i].source_irq, madt->isos[i].gsi, madt->isos[i].flags);
        }
    }
    serial64_print("\n");

    serial64_print("Timer:\n");
    serial64_printf("  Active Timer: %s\n", timer_st->active ? "Local APIC Timer" : "PIT (Legacy)");
    serial64_printf("  Calibration Source: %s\n", timer_st->calibrated ? timer_st->calib_source : "Uncalibrated");
    serial64_printf("  Calibrated Frequency: %d MHz\n", (uint32_t)(timer_st->timer_frequency_hz / 1000000ULL));
    serial64_print("  Configured Rate: 100 Hz\n");
    serial64_printf("  LVT Mode: Periodic (Vector 0x%x)\n", APIC_TIMER_VECTOR);
    serial64_print("  Legacy 8259 PIC: MASKED (Fully Disabled)\n\n");

    serial64_print("SMP Cores:\n");
    serial64_printf("  Total Detected: %d\n", s_smp_topology.total_cores);
    for (uint32_t i = 0; i < s_smp_topology.total_cores; i++) {
        serial64_printf("  Core %d: APIC ID %d (%s, %s)\n",
                        i, s_smp_topology.cores[i].apic_id,
                        s_smp_topology.cores[i].is_bsp ? "BSP" : "AP",
                        s_smp_topology.cores[i].enabled ? "Enabled" : "Disabled");
    }
    serial64_print("\n");

    bool sub_pass = s_apic_status.enabled && ioapic_inv->initialized && timer_st->active;
    serial64_printf("Interrupt Subsystem: %s\n", sub_pass ? "PASS" : "FAIL");
    serial64_print("=========================================\n\n");
}

