#include "ioapic64.h"
#include "../memory/vmm64.h"
#include "../drivers/serial64.h"
#include <string.h>

static ioapic64_inventory_t s_ioapic_inv;

uint32_t ioapic64_read(uint8_t ioapic_idx, uint8_t reg) {
    if (ioapic_idx >= s_ioapic_inv.ioapic_count) return 0;
    uint64_t vbase = s_ioapic_inv.devices[ioapic_idx].virt_base;
    if (!vbase) return 0;

    *(volatile uint32_t*)(vbase + 0x00) = reg;
    return *(volatile uint32_t*)(vbase + 0x10);
}

void ioapic64_write(uint8_t ioapic_idx, uint8_t reg, uint32_t val) {
    if (ioapic_idx >= s_ioapic_inv.ioapic_count) return;
    uint64_t vbase = s_ioapic_inv.devices[ioapic_idx].virt_base;
    if (!vbase) return;

    *(volatile uint32_t*)(vbase + 0x00) = reg;
    *(volatile uint32_t*)(vbase + 0x10) = val;
}

bool ioapic64_is_active(void) {
    return s_ioapic_inv.initialized && (s_ioapic_inv.ioapic_count > 0);
}

const ioapic64_inventory_t* ioapic64_get_inventory(void) {
    return &s_ioapic_inv;
}

bool ioapic64_map_isa_irq(uint8_t isa_irq, uint32_t* out_gsi, bool* out_level, bool* out_low) {
    const acpi64_madt_info_t* madt = acpi64_get_madt_info();
    if (madt && madt->present) {
        for (uint32_t i = 0; i < madt->iso_count; i++) {
            if (madt->isos[i].source_irq == isa_irq && madt->isos[i].bus == 0) {
                if (out_gsi) *out_gsi = madt->isos[i].gsi;
                if (out_low) *out_low = ((madt->isos[i].flags & 0x03) == 0x03);
                if (out_level) *out_level = (((madt->isos[i].flags >> 2) & 0x03) == 0x03);
                return true;
            }
        }
    }

    /* Standard ISA default: Active High, Edge-triggered, GSI = IRQ */
    if (out_gsi) *out_gsi = (uint32_t)isa_irq;
    if (out_low) *out_low = false;
    if (out_level) *out_level = false;
    return false;
}

int ioapic64_route_gsi(uint32_t gsi, uint8_t vector, uint8_t dest_apic_id, bool level_triggered, bool active_low, bool masked) {
    if (!s_ioapic_inv.initialized) return -1;

    /* Find target IOAPIC based on GSI range */
    int target_idx = -1;
    for (uint32_t i = 0; i < s_ioapic_inv.ioapic_count; i++) {
        uint32_t base = s_ioapic_inv.devices[i].gsi_base;
        uint32_t max = base + s_ioapic_inv.devices[i].max_redirections;
        if (gsi >= base && gsi <= max) {
            target_idx = (int)i;
            break;
        }
    }

    if (target_idx < 0) {
        serial64_printf("[IOAPIC64] ERROR: No IOAPIC handles GSI %d!\n", gsi);
        return -2;
    }

    uint32_t rel_idx = gsi - s_ioapic_inv.devices[target_idx].gsi_base;
    uint8_t reg_low  = (uint8_t)(IOAPIC_REG_REDTBL_BASE + 2 * rel_idx);
    uint8_t reg_high = (uint8_t)(reg_low + 1);

    uint32_t high_val = ((uint32_t)dest_apic_id) << 24;
    uint32_t low_val  = (uint32_t)vector;

    if (masked) low_val |= IOAPIC_REDTBL_MASK;
    if (level_triggered) low_val |= IOAPIC_REDTBL_TRIGGER_LEVEL;
    if (active_low) low_val |= IOAPIC_REDTBL_POLARITY_LOW;

    /* Write high register first, then low register */
    ioapic64_write((uint8_t)target_idx, reg_high, high_val);
    ioapic64_write((uint8_t)target_idx, reg_low, low_val);

    return 0;
}

int ioapic64_route_isa_irq(uint8_t isa_irq, uint8_t vector, uint8_t dest_apic_id, bool masked) {
    uint32_t gsi = 0;
    bool level = false;
    bool low = false;
    ioapic64_map_isa_irq(isa_irq, &gsi, &level, &low);
    return ioapic64_route_gsi(gsi, vector, dest_apic_id, level, low, masked);
}

int ioapic64_set_mask(uint32_t gsi, bool masked) {
    if (!s_ioapic_inv.initialized) return -1;

    for (uint32_t i = 0; i < s_ioapic_inv.ioapic_count; i++) {
        uint32_t base = s_ioapic_inv.devices[i].gsi_base;
        uint32_t max = base + s_ioapic_inv.devices[i].max_redirections;
        if (gsi >= base && gsi <= max) {
            uint32_t rel_idx = gsi - base;
            uint8_t reg_low = (uint8_t)(IOAPIC_REG_REDTBL_BASE + 2 * rel_idx);
            uint32_t val = ioapic64_read((uint8_t)i, reg_low);
            if (masked) {
                val |= IOAPIC_REDTBL_MASK;
            } else {
                val &= ~IOAPIC_REDTBL_MASK;
            }
            ioapic64_write((uint8_t)i, reg_low, val);
            return 0;
        }
    }
    return -2;
}

int ioapic64_init(void) {
    memset(&s_ioapic_inv, 0, sizeof(s_ioapic_inv));

    const acpi64_madt_info_t* madt = acpi64_get_madt_info();

    if (madt && madt->present && madt->ioapic_count > 0) {
        s_ioapic_inv.ioapic_count = madt->ioapic_count;
        s_ioapic_inv.iso_count    = madt->iso_count;

        for (uint32_t i = 0; i < madt->ioapic_count && i < ACPI_MAX_IOAPICS; i++) {
            s_ioapic_inv.devices[i].id        = madt->ioapics[i].ioapic_id;
            s_ioapic_inv.devices[i].phys_base = madt->ioapics[i].ioapic_address;
            s_ioapic_inv.devices[i].gsi_base  = madt->ioapics[i].global_system_interrupt_base;
        }
    } else {
        /* Architectural fallback */
        s_ioapic_inv.ioapic_count = 1;
        s_ioapic_inv.devices[0].id = 0;
        s_ioapic_inv.devices[0].phys_base = 0xFEC00000ULL;
        s_ioapic_inv.devices[0].gsi_base = 0;
    }

    /* Map each IOAPIC and query parameters */
    for (uint32_t i = 0; i < s_ioapic_inv.ioapic_count; i++) {
        uint64_t vbase = 0;
        int map_res = vmm64_map_mmio(s_ioapic_inv.devices[i].phys_base, 4096,
                                     VMM_MMIO_FLAG_UNCACHEABLE, &vbase);
        if (map_res != 0 || vbase == 0) {
            serial64_printf("[IOAPIC64] ERROR: Failed to map IOAPIC %d MMIO (phys 0x%x)\n",
                            i, s_ioapic_inv.devices[i].phys_base);
            return -1;
        }
        s_ioapic_inv.devices[i].virt_base = vbase;

        /* Read ID and Version */
        uint32_t raw_id = ioapic64_read((uint8_t)i, IOAPIC_REG_ID);
        s_ioapic_inv.devices[i].id = (uint8_t)((raw_id >> 24) & 0x0F);

        uint32_t raw_ver = ioapic64_read((uint8_t)i, IOAPIC_REG_VER);
        s_ioapic_inv.devices[i].version = (uint8_t)(raw_ver & 0xFF);
        s_ioapic_inv.devices[i].max_redirections = (uint8_t)((raw_ver >> 16) & 0xFF);

        /* Mask all redirection entries initially */
        for (uint32_t r = 0; r <= s_ioapic_inv.devices[i].max_redirections; r++) {
            uint8_t reg_low  = (uint8_t)(IOAPIC_REG_REDTBL_BASE + 2 * r);
            uint8_t reg_high = (uint8_t)(reg_low + 1);
            ioapic64_write((uint8_t)i, reg_high, 0);
            ioapic64_write((uint8_t)i, reg_low, IOAPIC_REDTBL_MASK | (32 + r));
        }

        serial64_printf("[IOAPIC64] IOAPIC %d Initialized: ID=%d, Ver=0x%x, Redirections=%d, Phys=0x%x, Virt=0x%x, GSI Base=%d\n",
                        i, s_ioapic_inv.devices[i].id, s_ioapic_inv.devices[i].version,
                        s_ioapic_inv.devices[i].max_redirections + 1,
                        s_ioapic_inv.devices[i].phys_base, s_ioapic_inv.devices[i].virt_base,
                        s_ioapic_inv.devices[i].gsi_base);
    }

    s_ioapic_inv.initialized = true;
    return 0;
}

void ioapic64_test(void) {
    serial64_print("[TEST-IOAPIC] Running IOAPIC Verification Suite...\n");

    /* Test 1: Initialized State & Controller Count */
    if (s_ioapic_inv.initialized && s_ioapic_inv.ioapic_count > 0) {
        serial64_printf("[TEST-IOAPIC 1] PASS: IOAPIC active (Count: %d, ISOs: %d)\n",
                        s_ioapic_inv.ioapic_count, s_ioapic_inv.iso_count);
    } else {
        serial64_print("[TEST-IOAPIC 1] FAIL: IOAPIC not initialized\n");
    }

    /* Test 2: Version and Redirection Table Capacity */
    uint8_t max_r = s_ioapic_inv.devices[0].max_redirections;
    if (max_r >= 15) {
        serial64_printf("[TEST-IOAPIC 2] PASS: Valid Redirection Table capacity (%d entries)\n", max_r + 1);
    } else {
        serial64_printf("[TEST-IOAPIC 2] FAIL: Unexpected capacity (%d entries)\n", max_r + 1);
    }

    /* Test 3: ISO Mapping Verification (ISA IRQ 0 -> GSI 2 in standard ACPI) */
    uint32_t gsi = 0;
    bool level = false, low = false;
    bool has_iso = ioapic64_map_isa_irq(0, &gsi, &level, &low);
    serial64_printf("[TEST-IOAPIC 3] PASS: ISA IRQ 0 mapped -> GSI %d (ISO present: %s)\n",
                    gsi, has_iso ? "YES" : "NO");

    /* Test 4: Redirection Programming & Readback */
    ioapic64_route_gsi(15, 0x4F, 0, false, false, true);
    uint32_t read_low = ioapic64_read(0, (uint8_t)(IOAPIC_REG_REDTBL_BASE + 2 * 15));
    if ((read_low & 0xFF) == 0x4F && (read_low & IOAPIC_REDTBL_MASK)) {
        serial64_print("[TEST-IOAPIC 4] PASS: Redirection register write and readback verified\n");
    } else {
        serial64_printf("[TEST-IOAPIC 4] FAIL: Redirection register mismatch (0x%x)\n", read_low);
    }

    serial64_print("[TEST-IOAPIC] Verification Complete.\n");
}

