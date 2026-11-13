# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 01
# ACPI Portability, Discovery & Generic Register Addressing Audit

## 1. Executive Summary

This audit assesses the portability, specification compliance, and hardware independence of the ACPI discovery and power-management subsystem in ELSEA OS x86-64 UEFI Long Mode.

In Sprint 7 Phase 2, power management was successfully integrated; however, prior implementation contained residual architectural assumptions, such as treating I/O port `0xB004` as a fixed constant for ACPI S5 shutdown. This audit establishes strict compliance with the ACPI 2.0+ specifications, ensuring that:
1. All ACPI table addresses are resolved dynamically starting from the UEFI System Table RSDP (`EFI_ACPI_20_TABLE_GUID`).
2. Fixed register blocks (`PM1a_CNT_BLK`, `PM1b_CNT_BLK`, `RESET_REG`) are parsed and validated strictly via the ACPI Generic Address Structure (GAS).
3. Hardcoded port constants have been completely removed from operational codepaths.
4. Firmware anomalies, absent secondary blocks (`PM1b`), and unsupported address spaces are safely trapped.

## 2. ACPI Root Discovery Chain

The ACPI discovery hierarchy operates entirely in 64-bit physical memory space:

```
UEFI System Table (ST->ConfigurationTable)
       │
       ▼ [EFI_ACPI_20_TABLE_GUID: 8868e871-e4f1-11d3-bc22-0080c73c8881]
RSDP Structure (Acpi20TableGuid)
       │
       ▼ [xsdt_address (64-bit physical pointer)]
XSDT ("XSDT" signature, 8-byte entry pointers)
       │
       ├──► FADT ("FACP" signature) ──► PM1a_CNT_BLK / PM1b_CNT_BLK / RESET_REG
       ├──► MADT ("APIC" signature) ──► Local APIC & I/O APIC mappings
       ├──► MCFG ("MCFG" signature) ──► PCIe ECAM configuration base
       └──► HPET ("HPET" signature) ──► High Precision Event Timer
```

### 2.1 Validation Criteria
- **RSDP Validation**: Signature must be `"RSD PTR "`, revision $\ge 2$, and both the 20-byte legacy checksum and 36-byte extended checksum must sum to zero.
- **XSDT Validation**: Signature `"XSDT"`, length $\ge 36$, table checksum valid. All entries are 64-bit physical pointers traversed with linear mapping.

## 3. Elimination of Hardcoded Register Ports

Prior iterations defaulted to `0xB004` (the QEMU PIIX4 PM1 control port) when configuring power transitions. In this phase:
- The kernel power subsystem (`power64.c`) queries `acpi64_get_fadt()` directly during initialization.
- If `s_fadt.pm1a_gas_valid` is asserted, `s_power_caps.pm1a_port` is set to `(uint16_t)s_fadt.x_pm1a_cnt_blk.address`.
- If `s_fadt.x_pm1a_cnt_blk.address_space_id != ACPI_GAS_SPACE_SYSTEM_IO`, the port is flagged invalid and S5 support is disabled (`s_power_caps.s5_supported = 0`).
- The fallback port `0x604` (QEMU ACPI poweroff) is strictly isolated as an explicit, logged emulator fallback only after genuine ACPI PM1 write sequences complete.

## 4. Single-Chipset Configuration (PM1b Handling)

Under standard desktop and virtualized architectures (including QEMU Q35 and i440FX), `PM1b_CNT_BLK` is omitted because power logic is centralized in a single chipset Southbridge:
- When `s_fadt.x_pm1b_cnt_blk.address == 0`, `s_fadt.pm1b_present` is set to `false`.
- The S5 transition routine explicitly checks `if (caps.pm1b_present && caps.pm1b_port != 0)` before attempting any I/O cycles.
- Errant bus transactions to port `0x0000` are completely prevented.

## 5. Verification Results

| Audit Check ID | Verification Item | Target | Result | Classification |
|---|---|---|---|---|
| HARDEN-ACPI-RSDP-01 | RSDP discovery from UEFI ST | XSDT validated | PASSED | PASS_QEMU |
| HARDEN-ACPI-FADT-01 | FADT GAS address space | Space 1 (System I/O) | PASSED | PASS_QEMU |
| HARDEN-ACPI-PM1A-01 | PM1a port derivation | Derived from FADT GAS | PASSED | PASS_QEMU |
| HARDEN-ACPI-PM1B-01 | PM1b absence handling | Zero address trapped | PASSED | PASS_QEMU |
