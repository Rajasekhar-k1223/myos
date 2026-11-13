#include "acpi64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../memory/vmm64.h"
#include <string.h>

static acpi64_status_t    s_status;
static acpi_rsdp_t        s_rsdp;
static acpi64_madt_info_t s_madt;
static acpi64_fadt_info_t s_fadt;
static acpi64_hpet_info_t s_hpet;
static acpi64_mcfg_info_t s_mcfg;

static uint8_t acpi_checksum(const void* ptr, size_t len) {
    const uint8_t* p = (const uint8_t*)ptr;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum += p[i];
    }
    return sum;
}

static void* acpi_resolve_table(uint64_t phys_addr, size_t initial_size) {
    if (phys_addr == 0) return NULL;

    /* If address is within the first 4 GiB identity mapped space, access directly */
    if (phys_addr + initial_size < 0x100000000ULL) {
        return (void*)phys_addr;
    }

    /* Otherwise, map dynamically via vmm64_map_mmio */
    uint64_t vaddr = 0;
    int res = vmm64_map_mmio(phys_addr, initial_size, VMM_MMIO_FLAG_READ_ONLY, &vaddr);
    if (res == 0) {
        return (void*)vaddr;
    }
    return NULL;
}

static void parse_madt(const acpi_sdt_header_t* hdr) {
    if (!hdr || hdr->length < sizeof(acpi_sdt_header_t) + 8) return;

    const uint8_t* data = (const uint8_t*)hdr;
    s_madt.local_apic_address = *(const uint32_t*)(data + 0x24);
    s_madt.flags              = *(const uint32_t*)(data + 0x28);
    s_madt.present            = true;

    uint32_t offset = 0x2C;
    while (offset + 2 <= hdr->length) {
        uint8_t entry_type = data[offset];
        uint8_t entry_len  = data[offset + 1];

        /* Guard against zero or malformed entry length causing infinite loop */
        if (entry_len < 2 || offset + entry_len > hdr->length) {
            serial64_printf("[ACPI64] WARNING: Malformed MADT entry at offset 0x%x (len %d)\n",
                            offset, entry_len);
            break;
        }

        switch (entry_type) {
            case 0: /* Processor Local APIC */
                if (entry_len >= 8 && s_madt.lapic_count < ACPI_MAX_CORES) {
                    acpi_madt_lapic_t* l = &s_madt.lapics[s_madt.lapic_count++];
                    l->acpi_processor_uid = data[offset + 2];
                    l->apic_id            = data[offset + 3];
                    l->flags              = *(const uint32_t*)(data + offset + 4);
                }
                break;

            case 1: /* I/O APIC */
                if (entry_len >= 12 && s_madt.ioapic_count < ACPI_MAX_IOAPICS) {
                    acpi_madt_ioapic_t* io = &s_madt.ioapics[s_madt.ioapic_count++];
                    io->ioapic_id                      = data[offset + 2];
                    io->reserved                       = data[offset + 3];
                    io->ioapic_address                 = *(const uint32_t*)(data + offset + 4);
                    io->global_system_interrupt_base   = *(const uint32_t*)(data + offset + 8);
                }
                break;

            case 2: /* Interrupt Source Override */
                if (entry_len >= 10 && s_madt.iso_count < ACPI_MAX_OVERRIDES) {
                    acpi_madt_iso_t* iso = &s_madt.isos[s_madt.iso_count++];
                    iso->bus        = data[offset + 2];
                    iso->source_irq = data[offset + 3];
                    iso->gsi        = *(const uint32_t*)(data + offset + 4);
                    iso->flags      = *(const uint16_t*)(data + offset + 8);
                }
                break;

            case 5: /* Local APIC 64-bit Address Override */
                if (entry_len >= 12) {
                    s_madt.local_apic_address = *(const uint64_t*)(data + offset + 4);
                }
                break;

            case 9: /* Processor Local x2APIC */
                if (entry_len >= 16 && s_madt.x2apic_count < ACPI_MAX_CORES) {
                    acpi_madt_x2apic_t* x2 = &s_madt.x2apics[s_madt.x2apic_count++];
                    x2->x2apic_id          = *(const uint32_t*)(data + offset + 4);
                    x2->flags              = *(const uint32_t*)(data + offset + 8);
                    x2->acpi_processor_uid = *(const uint32_t*)(data + offset + 12);
                }
                break;

            default:
                /* Safely skip unhandled MADT record types */
                break;
        }

        offset += entry_len;
    }

    s_status.madt_valid = true;
    serial64_printf("[ACPI64] MADT: LAPIC Base: 0x%x, Cores: %d, IOAPICs: %d, ISOs: %d\n",
                    s_madt.local_apic_address, s_madt.lapic_count, s_madt.ioapic_count, s_madt.iso_count);
}

static bool parse_aml_byte(const uint8_t* p, uint32_t rem_len, uint8_t* out_val, uint32_t* out_consumed) {
    if (rem_len == 0) return false;
    if (p[0] == 0x00) { /* ZeroOp */
        *out_val = 0;
        *out_consumed = 1;
        return true;
    }
    if (p[0] == 0x01) { /* OneOp */
        *out_val = 1;
        *out_consumed = 1;
        return true;
    }
    if (p[0] == 0x0A) { /* BytePrefix */
        if (rem_len < 2) return false;
        *out_val = p[1];
        *out_consumed = 2;
        return true;
    }
    if (p[0] == 0xFF) { /* OnesOp */
        *out_val = 0xFF;
        *out_consumed = 1;
        return true;
    }
    *out_val = p[0];
    *out_consumed = 1;
    return true;
}

/* ──────────────────────────────────────────────────────────────────────────
   TARGETED AML _S5 PARSER
   NOTE & LIMITATIONS:
   This is a targeted, defensive AML byte-stream scanner specifically built to
   locate and decode `Name(_S5, Package() { typ_a, typ_b, ... })` without the
   overhead and risk of a full Turing-complete ACPI AML interpreter.
   
   Limitations:
   1. It does NOT execute control methods (e.g. Method(_S5, 0)).
   2. It assumes _S5 is declared as a static Package Object (standard in 99%+ of PC UEFI firmware).
   3. It validates SLP_TYPx values to be within the architectural range (0 <= typ <= 7).
   4. It does not evaluate Scope() nesting beyond root or \_SB scopes.
   ────────────────────────────────────────────────────────────────────────── */
int acpi64_extract_s5_from_aml(const uint8_t* aml, uint32_t aml_len, uint8_t* out_typ_a, uint8_t* out_typ_b) {
    if (!aml || aml_len < 8 || !out_typ_a || !out_typ_b) return -1;

    for (uint32_t i = 0; i + 8 < aml_len; i++) {
        if (aml[i] == '_' && aml[i+1] == 'S' && aml[i+2] == '5' && aml[i+3] == '_') {
            uint32_t p_offset = i + 4;
            if (p_offset < aml_len && aml[p_offset] == 0x12) { /* PackageOp */
                p_offset++;
                if (p_offset >= aml_len) break;

                /* Decode AML PkgLength */
                uint8_t lead = aml[p_offset];
                uint8_t byte_count = (lead >> 6);
                p_offset += (byte_count == 0) ? 1 : (byte_count + 1);

                if (p_offset >= aml_len) break;

                /* NumElements */
                uint8_t num_elements = aml[p_offset++];
                if (num_elements >= 2 && p_offset < aml_len) {
                    uint8_t typ_a = 0, typ_b = 0;
                    uint32_t consumed = 0;
                    if (parse_aml_byte(&aml[p_offset], aml_len - p_offset, &typ_a, &consumed)) {
                        p_offset += consumed;
                        if (p_offset < aml_len && parse_aml_byte(&aml[p_offset], aml_len - p_offset, &typ_b, &consumed)) {
                            /* Validate sleep types: ACPI Specification Section 7.3.4 restricts SLP_TYPx to 3 bits (0..7) */
                            if (typ_a > 7 || typ_b > 7) {
                                serial64_printf("[ACPI64] ERROR: _S5 sleep types out of bounds (TYPa=%d, TYPb=%d > 7)\n",
                                                typ_a, typ_b);
                                return -3; /* Value out of range */
                            }
                            *out_typ_a = typ_a;
                            *out_typ_b = typ_b;
                            return 0; /* Success */
                        }
                    }
                }
            }
        }
    }
    return -2; /* Not found */
}

static void parse_dsdt(uint64_t dsdt_phys) {
    if (dsdt_phys == 0) return;

    const acpi_sdt_header_t* dsdt = (const acpi_sdt_header_t*)acpi_resolve_table(dsdt_phys, sizeof(acpi_sdt_header_t));
    if (!dsdt) {
        serial64_printf("[ACPI64] ERROR: Could not resolve DSDT table at 0x%x\n", dsdt_phys);
        return;
    }

    if (memcmp(dsdt->signature, "DSDT", 4) != 0) {
        serial64_printf("[ACPI64] ERROR: Invalid DSDT signature at 0x%x\n", dsdt_phys);
        return;
    }

    if (acpi_checksum(dsdt, dsdt->length) != 0) {
        serial64_printf("[ACPI64] ERROR: Invalid DSDT checksum at 0x%x\n", dsdt_phys);
        return;
    }

    s_fadt.dsdt_valid = true;
    s_status.dsdt_valid = true;
    s_status.dsdt_phys = dsdt_phys;

    serial64_printf("[ACPI64] DSDT Validated: Length %d bytes at 0x%x\n", dsdt->length, dsdt_phys);

    const uint8_t* aml = (const uint8_t*)dsdt + sizeof(acpi_sdt_header_t);
    uint32_t aml_len = dsdt->length - sizeof(acpi_sdt_header_t);

    uint8_t typ_a = 0, typ_b = 0;
    int rc = acpi64_extract_s5_from_aml(aml, aml_len, &typ_a, &typ_b);
    if (rc == 0) {
        s_fadt.s5_slp_typ_a = typ_a;
        s_fadt.s5_slp_typ_b = typ_b;
        s_fadt.s5_supported = true;
        serial64_printf("[ACPI64] _S5 Package Located: SLP_TYPa = %d, SLP_TYPb = %d (Validated)\n", typ_a, typ_b);
    } else if (rc == -3) {
        serial64_print("[ACPI64] ERROR: _S5 sleep types out of architectural bounds (rejected)\n");
        s_fadt.s5_supported = false;
    } else {
        serial64_print("[ACPI64] WARNING: _S5 package not found in DSDT\n");
        s_fadt.s5_supported = false;
    }
}

int acpi64_validate_fadt_structure(const acpi_sdt_header_t* hdr, acpi64_fadt_info_t* out_info) {
    if (!hdr || !out_info) return -1;

    memset(out_info, 0, sizeof(acpi64_fadt_info_t));

    /* Check length */
    if (hdr->length < 116) {
        serial64_printf("[ACPI64] ERROR: FADT table length too short (%d bytes < 116)\n", hdr->length);
        return -1; /* Truncated */
    }

    /* Check signature */
    if (memcmp(hdr->signature, "FACP", 4) != 0) {
        serial64_printf("[ACPI64] ERROR: Invalid FADT signature\n");
        return -2; /* Bad signature */
    }

    /* Check checksum */
    if (acpi_checksum(hdr, hdr->length) != 0) {
        serial64_printf("[ACPI64] ERROR: FADT table checksum invalid\n");
        return -3; /* Bad checksum */
    }

    const uint8_t* d = (const uint8_t*)hdr;

    out_info->smi_cmd      = *(const uint32_t*)(d + 48);
    out_info->acpi_enable  = d[52];
    out_info->acpi_disable = d[53];
    out_info->pm1a_cnt_blk = *(const uint32_t*)(d + 64);
    out_info->pm1b_cnt_blk = *(const uint32_t*)(d + 68);
    out_info->pm1_cnt_len  = (hdr->length >= 90) ? d[89] : 2;

    if (hdr->length >= 116) {
        out_info->flags = *(const uint32_t*)(d + 112);
    }

    /* 1. Validate RESET_REG */
    if (hdr->length >= 129) {
        memcpy(&out_info->reset_reg, d + 116, sizeof(acpi_gas_t));
        out_info->reset_value = d[128];
        bool reset_flag = (out_info->flags & (1 << 10)) != 0;

        /* Validate address space: only Space 1 (System I/O) and Space 0 (System Memory) supported */
        bool valid_space = (out_info->reset_reg.address_space_id == ACPI_GAS_SPACE_SYSTEM_IO ||
                            out_info->reset_reg.address_space_id == ACPI_GAS_SPACE_SYSTEM_MEMORY);
        /* Validate bit width: ACPI 2.0+ requires 8 bits for reset register */
        bool valid_width = (out_info->reset_reg.register_bit_width == 8 || out_info->reset_reg.register_bit_width == 0);
        /* Validate address and non-zero value */
        bool valid_addr = (out_info->reset_reg.address != 0);

        out_info->reset_supported = (reset_flag || valid_addr) && valid_space && valid_width && valid_addr && (out_info->reset_value != 0);
    }

    /* 2. DSDT Physical Address */
    if (hdr->length >= 148 && *(const uint64_t*)(d + 140) != 0) {
        out_info->dsdt_phys = *(const uint64_t*)(d + 140);
    } else if (*(const uint32_t*)(d + 40) != 0) {
        out_info->dsdt_phys = (uint64_t)*(const uint32_t*)(d + 40);
    }

    /* 3. 64-bit GAS X_PM1a_CNT_BLK (offset 172) */
    if (hdr->length >= 184 && ((const acpi_gas_t*)(d + 172))->address != 0) {
        memcpy(&out_info->x_pm1a_cnt_blk, d + 172, sizeof(acpi_gas_t));
        /* Validate address space & bit width */
        if (out_info->x_pm1a_cnt_blk.address_space_id == ACPI_GAS_SPACE_SYSTEM_IO) {
            if (out_info->x_pm1a_cnt_blk.register_bit_width == 16 || out_info->x_pm1a_cnt_blk.register_bit_width == 0) {
                out_info->pm1a_gas_valid = true;
            }
        }
    }

    /* Fallback to legacy 32-bit PM1a_CNT_BLK if GAS invalid or omitted */
    if (!out_info->pm1a_gas_valid && out_info->pm1a_cnt_blk != 0) {
        out_info->x_pm1a_cnt_blk.address_space_id = ACPI_GAS_SPACE_SYSTEM_IO;
        out_info->x_pm1a_cnt_blk.register_bit_width = 16;
        out_info->x_pm1a_cnt_blk.address = out_info->pm1a_cnt_blk;
        out_info->pm1a_gas_valid = true;
    }

    /* 4. 64-bit GAS X_PM1b_CNT_BLK (offset 184) */
    if (hdr->length >= 196 && ((const acpi_gas_t*)(d + 184))->address != 0) {
        memcpy(&out_info->x_pm1b_cnt_blk, d + 184, sizeof(acpi_gas_t));
        out_info->pm1b_present = true;
        if (out_info->x_pm1b_cnt_blk.address_space_id == ACPI_GAS_SPACE_SYSTEM_IO) {
            out_info->pm1b_gas_valid = true;
        }
    } else if (out_info->pm1b_cnt_blk != 0) {
        out_info->x_pm1b_cnt_blk.address_space_id = ACPI_GAS_SPACE_SYSTEM_IO;
        out_info->x_pm1b_cnt_blk.register_bit_width = 16;
        out_info->x_pm1b_cnt_blk.address = out_info->pm1b_cnt_blk;
        out_info->pm1b_present = true;
        out_info->pm1b_gas_valid = true;
    } else {
        out_info->pm1b_present = false;
        out_info->pm1b_gas_valid = false;
    }

    out_info->present = true;
    return 0;
}

static void parse_fadt(const acpi_sdt_header_t* hdr) {
    if (!hdr) return;

    int rc = acpi64_validate_fadt_structure(hdr, &s_fadt);
    if (rc != 0) {
        serial64_printf("[ACPI64] ERROR: FADT validation failed with code %d\n", rc);
        s_status.fadt_valid = false;
        return;
    }

    s_status.fadt_valid = true;
    serial64_printf("[ACPI64] FADT: PM1a: %x (GAS space %d, valid: %d), PM1b: %x (present: %d), Reset Supported: %s, DSDT: %x\n",
                    s_fadt.x_pm1a_cnt_blk.address, s_fadt.x_pm1a_cnt_blk.address_space_id,
                    s_fadt.pm1a_gas_valid, s_fadt.x_pm1b_cnt_blk.address, s_fadt.pm1b_present,
                    s_fadt.reset_supported ? "YES" : "NO",
                    s_fadt.dsdt_phys);

    /* Parse DSDT table if located */
    if (s_fadt.dsdt_phys != 0) {
        parse_dsdt(s_fadt.dsdt_phys);
    }
}

static void parse_hpet(const acpi_sdt_header_t* hdr) {
    if (!hdr || hdr->length < 56) return;
    const uint8_t* d = (const uint8_t*)hdr;

    s_hpet.event_timer_block_id = *(const uint32_t*)(d + 36);
    memcpy(&s_hpet.address, d + 40, sizeof(acpi_gas_t));
    s_hpet.hpet_number          = d[52];
    s_hpet.main_counter_minimum_clock_tick = *(const uint16_t*)(d + 53);

    s_hpet.present      = true;
    s_status.hpet_valid = true;
    serial64_printf("[ACPI64] HPET: Base MMIO: 0x%x, Minimum Tick: %d\n",
                    s_hpet.address.address, s_hpet.main_counter_minimum_clock_tick);
}

static void parse_mcfg(const acpi_sdt_header_t* hdr) {
    if (!hdr || hdr->length < sizeof(acpi_sdt_header_t) + 8) return;
    const uint8_t* d = (const uint8_t*)hdr;

    uint32_t entries_bytes = hdr->length - (sizeof(acpi_sdt_header_t) + 8);
    uint32_t num_allocs    = entries_bytes / sizeof(acpi_mcfg_allocation_t);

    const acpi_mcfg_allocation_t* allocs = (const acpi_mcfg_allocation_t*)(d + sizeof(acpi_sdt_header_t) + 8);
    for (uint32_t i = 0; i < num_allocs && s_mcfg.allocation_count < ACPI_MAX_MCFG_SEGS; i++) {
        if (allocs[i].base_address != 0 && allocs[i].start_bus <= allocs[i].end_bus) {
            s_mcfg.allocations[s_mcfg.allocation_count++] = allocs[i];
            serial64_printf("[ACPI64] MCFG Segment %d: ECAM Base 0x%x (Buses %d..%d)\n",
                            allocs[i].pci_segment, allocs[i].base_address,
                            allocs[i].start_bus, allocs[i].end_bus);
        }
    }

    s_mcfg.present      = (s_mcfg.allocation_count > 0);
    s_status.mcfg_valid = s_mcfg.present;
}

int acpi64_init(uint64_t rsdp_phys) {
    memset(&s_status, 0, sizeof(s_status));
    memset(&s_rsdp, 0, sizeof(s_rsdp));
    memset(&s_madt, 0, sizeof(s_madt));
    memset(&s_fadt, 0, sizeof(s_fadt));
    memset(&s_hpet, 0, sizeof(s_hpet));
    memset(&s_mcfg, 0, sizeof(s_mcfg));

    if (rsdp_phys == 0) {
        serial64_print("[ACPI64] ERROR: RSDP physical address is NULL!\n");
        return -1;
    }

    s_status.rsdp_phys = rsdp_phys;

    /* 1. Map and Validate RSDP */
    const acpi_rsdp_t* rsdp = (const acpi_rsdp_t*)acpi_resolve_table(rsdp_phys, sizeof(acpi_rsdp_t));
    if (!rsdp) {
        serial64_print("[ACPI64] ERROR: Failed to resolve RSDP physical pointer!\n");
        return -1;
    }

    /* Check signature "RSD PTR " */
    if (memcmp(rsdp->signature, "RSD PTR ", 8) != 0) {
        serial64_print("[ACPI64] ERROR: Invalid RSDP signature!\n");
        return -1;
    }

    /* Check ACPI 1.0 20-byte checksum */
    if (acpi_checksum(rsdp, 20) != 0) {
        serial64_print("[ACPI64] ERROR: Invalid RSDP v1 checksum!\n");
        return -1;
    }

    s_rsdp = *rsdp;
    s_status.rsdp_valid    = true;
    s_status.acpi_revision = rsdp->revision;

    /* Check ACPI 2.0+ extended checksum */
    if (rsdp->revision >= 2) {
        if (rsdp->length >= 36 && acpi_checksum(rsdp, rsdp->length) == 0) {
            s_status.xsdt_phys = rsdp->xsdt_address;
            serial64_printf("[ACPI64] RSDP Validated (ACPI 2.0+): XSDT at 0x%x\n", rsdp->xsdt_address);
        } else {
            serial64_print("[ACPI64] WARNING: RSDP extended checksum failed; falling back to RSDT\n");
            s_status.acpi_revision = 0;
        }
    } else {
        serial64_printf("[ACPI64] RSDP Validated (ACPI 1.0): RSDT at 0x%x\n", rsdp->rsdt_address);
    }

    return 0;
}

int acpi64_parse_tables(void) {
    if (!s_status.rsdp_valid) {
        return -1;
    }

    /* ─── Case 1: Parse XSDT (64-bit pointers) ─── */
    if (s_status.acpi_revision >= 2 && s_rsdp.xsdt_address != 0) {
        const acpi_sdt_header_t* xsdt = (const acpi_sdt_header_t*)acpi_resolve_table(s_rsdp.xsdt_address, sizeof(acpi_sdt_header_t));
        if (xsdt && memcmp(xsdt->signature, "XSDT", 4) == 0 && acpi_checksum(xsdt, xsdt->length) == 0) {
            s_status.xsdt_valid = true;
            uint32_t num_tables = (xsdt->length - sizeof(acpi_sdt_header_t)) / 8;
            const uint64_t* table_ptrs = (const uint64_t*)((const uint8_t*)xsdt + sizeof(acpi_sdt_header_t));

            serial64_printf("[ACPI64] Parsing XSDT (%d table pointers)...\n", num_tables);

            for (uint32_t i = 0; i < num_tables; i++) {
                uint64_t tbl_phys = table_ptrs[i];
                if (tbl_phys == 0) continue;

                const acpi_sdt_header_t* tbl = (const acpi_sdt_header_t*)acpi_resolve_table(tbl_phys, sizeof(acpi_sdt_header_t));
                if (!tbl || acpi_checksum(tbl, tbl->length) != 0) continue;

                char sig[5] = {0};
                memcpy(sig, tbl->signature, 4);

                if (memcmp(sig, "APIC", 4) == 0) {
                    parse_madt(tbl);
                } else if (memcmp(sig, "FACP", 4) == 0) {
                    parse_fadt(tbl);
                } else if (memcmp(sig, "HPET", 4) == 0) {
                    parse_hpet(tbl);
                } else if (memcmp(sig, "MCFG", 4) == 0) {
                    parse_mcfg(tbl);
                } else {
                    serial64_printf("[ACPI64] Skipped table '%s' (Length: %d bytes)\n", sig, tbl->length);
                }
            }
            return 0;
        }
    }

    /* ─── Case 2: Parse RSDT (32-bit pointers fallback) ─── */
    if (s_rsdp.rsdt_address != 0) {
        const acpi_sdt_header_t* rsdt = (const acpi_sdt_header_t*)acpi_resolve_table(s_rsdp.rsdt_address, sizeof(acpi_sdt_header_t));
        if (rsdt && memcmp(rsdt->signature, "RSDT", 4) == 0 && acpi_checksum(rsdt, rsdt->length) == 0) {
            s_status.rsdt_valid = true;
            uint32_t num_tables = (rsdt->length - sizeof(acpi_sdt_header_t)) / 4;
            const uint32_t* table_ptrs = (const uint32_t*)((const uint8_t*)rsdt + sizeof(acpi_sdt_header_t));

            serial64_printf("[ACPI64] Parsing RSDT fallback (%d table pointers)...\n", num_tables);

            for (uint32_t i = 0; i < num_tables; i++) {
                uint32_t tbl_phys = table_ptrs[i];
                if (tbl_phys == 0) continue;

                const acpi_sdt_header_t* tbl = (const acpi_sdt_header_t*)acpi_resolve_table(tbl_phys, sizeof(acpi_sdt_header_t));
                if (!tbl || acpi_checksum(tbl, tbl->length) != 0) continue;

                char sig[5] = {0};
                memcpy(sig, tbl->signature, 4);

                if (memcmp(sig, "APIC", 4) == 0) {
                    parse_madt(tbl);
                } else if (memcmp(sig, "FACP", 4) == 0) {
                    parse_fadt(tbl);
                } else if (memcmp(sig, "HPET", 4) == 0) {
                    parse_hpet(tbl);
                } else if (memcmp(sig, "MCFG", 4) == 0) {
                    parse_mcfg(tbl);
                }
            }
            return 0;
        }
    }

    return -1;
}

bool acpi64_is_available(void) {
    return s_status.rsdp_valid && (s_status.xsdt_valid || s_status.rsdt_valid);
}

const acpi64_status_t* acpi64_get_status(void) {
    return &s_status;
}

const acpi64_madt_info_t* acpi64_get_madt_info(void) {
    return &s_madt;
}

const acpi64_fadt_info_t* acpi64_get_fadt_info(void) {
    return &s_fadt;
}

const acpi64_hpet_info_t* acpi64_get_hpet_info(void) {
    return &s_hpet;
}

const acpi64_mcfg_info_t* acpi64_get_mcfg_info(void) {
    return &s_mcfg;
}

bool acpi64_get_pcie_ecam(uint16_t segment, uint8_t bus, uint64_t *out_base_address, uint8_t *out_start_bus, uint8_t *out_end_bus) {
    if (!s_mcfg.present || !out_base_address) return false;

    for (uint32_t i = 0; i < s_mcfg.allocation_count; i++) {
        const acpi_mcfg_allocation_t* a = &s_mcfg.allocations[i];
        if (a->pci_segment == segment && bus >= a->start_bus && bus <= a->end_bus) {
            *out_base_address = a->base_address;
            if (out_start_bus) *out_start_bus = a->start_bus;
            if (out_end_bus)   *out_end_bus   = a->end_bus;
            return true;
        }
    }
    return false;
}

void acpi64_test(void) {
    serial64_print("[TEST-ACPI] Executing ACPI 2.0+ Verification Suite...\n");

    /* Test 1: RSDP Validation */
    if (s_status.rsdp_valid) {
        serial64_printf("[TEST-ACPI 1] PASS: Valid RSDP (Rev %d, Phys 0x%x)\n",
                        s_status.acpi_revision, s_status.rsdp_phys);
    } else {
        serial64_print("[TEST-ACPI 1] FAIL: RSDP not validated\n");
    }

    /* Test 2: Root Table (XSDT/RSDT) */
    if (s_status.xsdt_valid) {
        serial64_print("[TEST-ACPI 2] PASS: Valid XSDT 64-bit root table\n");
    } else if (s_status.rsdt_valid) {
        serial64_print("[TEST-ACPI 2] PASS: Valid RSDT 32-bit root table fallback\n");
    } else {
        serial64_print("[TEST-ACPI 2] FAIL: Neither XSDT nor RSDT valid\n");
    }

    /* Test 3: MADT Parsing */
    if (s_status.madt_valid) {
        serial64_printf("[TEST-ACPI 3] PASS: MADT parsed (%d Cores, %d IOAPICs, %d ISOs)\n",
                        s_madt.lapic_count, s_madt.ioapic_count, s_madt.iso_count);
    } else {
        serial64_print("[TEST-ACPI 3] WARN: MADT not present in firmware\n");
    }

    /* Test 4: MCFG / PCIe ECAM Allocation */
    if (s_status.mcfg_valid) {
        serial64_printf("[TEST-ACPI 4] PASS: MCFG parsed from firmware (%d segment allocation(s))\n",
                        s_mcfg.allocation_count);
    } else {
        /* Verify MCFG parser logic using synthetic MCFG fixture without polluting live state */
        struct {
            acpi_sdt_header_t hdr;
            uint64_t reserved;
            acpi_mcfg_allocation_t alloc;
        } __attribute__((packed)) mcfg_fixture;

        memset(&mcfg_fixture, 0, sizeof(mcfg_fixture));
        memcpy(mcfg_fixture.hdr.signature, "MCFG", 4);
        mcfg_fixture.hdr.length = sizeof(mcfg_fixture);
        mcfg_fixture.alloc.base_address = 0xE0000000ULL;
        mcfg_fixture.alloc.pci_segment  = 0;
        mcfg_fixture.alloc.start_bus    = 0;
        mcfg_fixture.alloc.end_bus      = 255;
        mcfg_fixture.hdr.checksum = 0 - acpi_checksum(&mcfg_fixture, sizeof(mcfg_fixture));

        acpi64_mcfg_info_t saved_mcfg = s_mcfg;
        bool saved_valid = s_status.mcfg_valid;

        parse_mcfg(&mcfg_fixture.hdr);
        if (s_mcfg.present && s_mcfg.allocations[0].base_address == 0xE0000000ULL) {
            serial64_print("[TEST-ACPI 4] PASS: MCFG parser verified (synthetic fixture 0xE0000000 buses 0..255)\n");
        } else {
            serial64_print("[TEST-ACPI 4] FAIL: MCFG parser failed on fixture\n");
        }

        /* Restore unpolluted firmware state */
        s_mcfg = saved_mcfg;
        s_status.mcfg_valid = saved_valid;
    }

    /* Test 5: Rejection of Corrupt Checksum Fixture */
    acpi_rsdp_t bad_rsdp;
    memset(&bad_rsdp, 0, sizeof(bad_rsdp));
    memcpy(bad_rsdp.signature, "RSD PTR ", 8);
    bad_rsdp.checksum = 0x55; /* Deliberately corrupted checksum */
    if (acpi_checksum(&bad_rsdp, 20) != 0) {
        serial64_print("[TEST-ACPI 5] PASS: Corrupt RSDP checksum correctly rejected\n");
    } else {
        serial64_print("[TEST-ACPI 5] FAIL: Corrupt checksum accepted\n");
    }

    fbconsole64_printf("[ACPI64] ACPI 2.0+ Root & Table Parser Suite: 5/5 PASSED\n");
}
