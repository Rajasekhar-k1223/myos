# ELSEA OS – Sprint 7 Phase 0: ACPI & Power Management Readiness Report

## 1. ACPI Implementation Baseline

In `src/arch/x86_64/drivers/acpi64.c`, ELSEA OS parses static ACPI tables directly from physical memory. The kernel resolves tables via identity mapping (< 4 GiB) or dynamic virtual mapping via `vmm64_map_mmio()`.

### Supported ACPI Tables
- **RSDP**: Verified for ACPI 1.0 (20-byte checksum) and ACPI 2.0+ (extended length and checksum).
- **XSDT**: 64-bit physical address array traversal.
- **RSDT**: 32-bit physical address array traversal (fallback).
- **MADT (`APIC`)**: Local APIC addresses, processor cores, IOAPIC addresses, and interrupt overrides.
- **FADT (`FACP`)**: SMI command port, ACPI enable/disable bytes, PM1a/PM1b control ports, `RESET_REG`.
- **HPET (`HPET`)**: Event timer block ID, base MMIO address, main counter minimum tick.
- **MCFG (`MCFG`)**: PCI Express memory-mapped configuration space base addresses and segment buses.

## 2. Power-Management Architecture Audit

### A. S5 State (System Soft-Off / Shutdown)
- **Current State**: `NOT IMPLEMENTED / BLOCKED`.
- **Technical Barrier**: In ACPI, entering S5 requires writing specific `SLP_TYPa` and `SLP_TYPb` values to `PM1a_CNT` and `PM1b_CNT` followed by setting the `SLP_EN` bit (bit 13).
- **The DSDT Dependency**: The values for `SLP_TYPa` and `SLP_TYPb` are **not static**. They are defined inside the ACPI DSDT (Differentiated System Description Table) within the AML object `\_S5` (typically a package containing `[SLP_TYPa, SLP_TYPb, Reserved, Reserved]`).
- **Absence of AML Engine**: Without an AML interpreter or a hardcoded heuristic bytecode scanner for `\_S5_`, the kernel cannot reliably know the SLP_TYP values across diverse hardware chipsets (Intel PCH vs AMD FCH vs QEMU).

### B. S3 State (Suspend to RAM / Sleep)
- **Current State**: `NOT IMPLEMENTED / BLOCKED`.
- **Technical Barrier**: S3 requires:
  1. Parsing `\_S3` in DSDT for sleep types.
  2. Setting up an ACPI waking vector in real mode (< 1 MB conventional memory) via the FACS (Firmware ACPI Control Structure).
  3. Saving CPU architectural state (registers, CR0/CR3/CR4, EFER, IDT, GDT).
  4. Flashing caches (`wbinvd`) and putting devices into D3hot/D3cold power states.
  5. Handling the real-mode resume trampoline back to Long Mode.
- **Verdict**: S3 is high-risk and unsuitable for early implementation without complete device driver power state management (D0 -> D3 transitions for NVMe, xHCI, e1000).

### C. DSDT, SSDT & AML Interpreter Availability
- **DSDT Discovery**: The physical address of the DSDT is located at offset 40 (32-bit pointer) or offset 140 (`X_DSDT` 64-bit pointer) within the FADT. While the address can be obtained, the contents of the DSDT are compiled ASL (AML bytecode).
- **AML Interpreter Status**: **ZERO AML INTERPRETER PRESENT**. Implementing a full ACPI Machine Language interpreter from scratch requires 15,000–30,000 lines of complex stack machine code. Integrating ACPICA (the Intel ACPI Component Architecture reference) would introduce substantial external baggage and C library dependencies.
- **Alternative - Lightweight AML Bytecode Scanner**: For targeted operations (such as extracting `\_S5` values or discovering `PNP0C50` I²C touchpads), a bounded, read-only AML pattern scanner can extract package values without a full recursive interpreter.

### D. ACPI Event Handling, Thermal, and Battery
- **Fixed Events & GPEs**: General Purpose Events (GPE block 0 / block 1) are unmapped and unserviced.
- **Battery Management**: Battery status (`_BST`, `_BIF`, `_BIX`) requires AML method evaluation. Zero support currently exists.
- **Thermal Zones**: Thermal management (`_TMP`, `_CRT`, `_PSV`) requires AML polling or GPE notification. Zero support currently exists.

## 3. Power-Management Readiness Verdict

```
+-----------------------------------+--------------------+-------------------------------------------+
| Capability                        | Status             | Feasibility & Path Forward                |
+-----------------------------------+--------------------+-------------------------------------------+
| ACPI Reset (Reboot)               | PARTIAL / FEASIBLE | FADT reset_reg port/MMIO write functional |
| ACPI S5 Soft Shutdown             | BLOCKED (AML)      | Requires AML S5 scanner or QEMU port 0x604|
| ACPI S3 Suspend to RAM            | BLOCKED (Complex)  | Deferred; requires FACS + D3 driver states|
| ACPI Thermal / Battery            | BLOCKED (AML)      | Requires AML method execution             |
| ACPI Fixed / GPE Events           | MISSING            | Requires SCI interrupt handler (IRQ 9)    |
+-----------------------------------+--------------------+-------------------------------------------+
```
