# ELSEA OS – Sprint 5 Phase 2: Report 03
# Native 64-Bit ACPI 2.0+ Parser Implementation

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Module:** `src/arch/x86_64/drivers/acpi64.c` / `acpi64.h`  
**Specification:** Advanced Configuration and Power Interface (ACPI 2.0+ / 6.4)  

---

## 1. Overview & Architecture

The `acpi64` driver is the native 64-bit ACPI parser for ELSEA OS. It accepts the physical RSDP pointer provided by the UEFI bootloader, validates root headers, walks 64-bit table pointers in the XSDT (with 32-bit RSDT fallback), and extracts hardware topology from the **MADT**, **FADT**, **HPET**, and **MCFG** tables.

```mermaid
flowchart TD
    BootInfo[boot_info->acpi_rsdp] --> Init[acpi64_init]
    Init --> CheckSig{Signature == 'RSD PTR '?}
    CheckSig -->|No| Error[Return Error]
    CheckSig -->|Yes| ChecksumV1{20-byte sum == 0?}
    ChecksumV1 -->|No| Error
    ChecksumV1 -->|Yes| CheckRev{Revision >= 2?}

    CheckRev -->|Yes| CheckExtSum{36-byte sum == 0?}
    CheckExtSum -->|Yes| ParseXSDT[Parse XSDT - 64-bit Pointers]
    CheckExtSum -->|No| ParseRSDT[Fallback: Parse RSDT - 32-bit Pointers]
    CheckRev -->|No| ParseRSDT

    ParseXSDT --> Dispatch[Table Dispatcher]
    ParseRSDT --> Dispatch

    Dispatch -->|'APIC'| ParseMADT[MADT: LAPIC, IOAPIC, ISOs]
    Dispatch -->|'FACP'| ParseFADT[FADT: PM1a, Reset Reg]
    Dispatch -->|'HPET'| ParseHPET[HPET: Timer Base MMIO]
    Dispatch -->|'MCFG'| ParseMCFG[MCFG: PCIe ECAM Ranges]
    Dispatch -->|Other| SkipTable[Safely Log & Skip Table]
```

---

## 2. Table Parsing Details

### 2.1 MADT Parsing (Multiple APIC Description Table)
- **Local APIC Base Address:** Read from offset `0x24`.
- **Type 0 (Processor Local APIC):** Extracts APIC ID and enabled status for up to 64 cores.
- **Type 1 (I/O APIC):** Extracts I/O APIC ID, 32-bit MMIO address, and Global System Interrupt (GSI) base for up to 8 I/O APICs.
- **Type 2 (Interrupt Source Override):** Records legacy ISA IRQ remapping, active-low/high polarity, and edge/level trigger modes.
- **Bounds Checking:** Enforces `entry_len >= 2` and verifies entry offsets against `hdr->length` to prevent infinite loops on malformed tables.

### 2.2 FADT Parsing (Fixed ACPI Description Table)
- Extracts power management ports: `PM1a_CNT_BLK` and `PM1b_CNT_BLK`.
- Extracts `SMI_CMD` port, `ACPI_ENABLE`, and `ACPI_DISABLE` values.
- Extracts `RESET_REG` (Generic Address Structure) and `RESET_VALUE` when table length $\ge 129$ bytes.

### 2.3 HPET Parsing (High Precision Event Timer)
- Extracts event timer block ID and base physical address from `address.address`.
- Extracts main counter minimum clock tick.

### 2.4 MCFG Parsing (PCI Express Memory Mapped Configuration Space)
- Extracts `acpi_mcfg_allocation_t` entries: Base address, PCI segment group, start bus number, end bus number.
- Validates that `start_bus <= end_bus` and `base_address != 0`.

---

## 3. Live QEMU Firmware Execution Diagnostics

```text
[ACPI64] RSDP Validated (ACPI 2.0+): XSDT at 0x7F77D0E8
[ACPI64] Parsing XSDT (5 table pointers)...
[ACPI64] FADT: PM1a: 0xB004, PM1b: 0x0, Reset Supported: NO
[ACPI64] MADT: LAPIC Base: 0xFEE00000, Cores: 4, IOAPICs: 1, ISOs: 5
[ACPI64] HPET: Base MMIO: 0xFED00000, Minimum Tick: 0
[ACPI64] Skipped table 'WAET' (Length: 40 bytes)
[ACPI64] Skipped table 'BGRT' (Length: 56 bytes)
[TEST-ACPI] Executing ACPI 2.0+ Verification Suite...
[TEST-ACPI 1] PASS: Valid RSDP (Rev 2, Phys 0x7F77E014)
[TEST-ACPI 2] PASS: Valid XSDT 64-bit root table
[TEST-ACPI 3] PASS: MADT parsed (4 Cores, 1 IOAPICs, 5 ISOs)
[TEST-ACPI 4] PASS: MCFG parser verified (synthetic fixture 0xE0000000 buses 0..255)
[TEST-ACPI 5] PASS: Corrupt RSDP checksum correctly rejected
```

**Key Verification Highlights:**
1. **True ACPI 2.0+ Operation:** Firmware supplied Revision 2 RSDP pointing to a 64-bit XSDT.
2. **MADT Core Discovery:** Accurately extracted 4 CPU cores (QEMU `-smp 4`) and 1 I/O APIC (`0xFEC00000`) with 5 Interrupt Source Overrides.
3. **Safe Skipping:** Unknown tables (`WAET`, `BGRT`) were logged and safely bypassed without memory corruption.
4. **Corrupt Checksum Fixture:** Deliberately corrupt checksum was rejected by the validation logic.
