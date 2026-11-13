# ELSEA OS – Sprint 7 Phase 2 Engineering Report 01
# ACPI Table Discovery & Structure Verification

## 1. Executive Summary
This report documents the verification, checksum auditing, and structure parsing of ACPI system tables in ELSEA OS x86-64 Long Mode under UEFI firmware (EDK II OVMF). The ACPI discovery subsystem establishes the hardware topology baseline required for native power management, sleep state transitions (S5 soft-off), and hardware reset.

## 2. Table Discovery Chain
Under UEFI Long Mode, table discovery bypasses the legacy BIOS EBDA search (0x9FC00–0x9FFFF) and physical memory scan (0xE0000–0xFFFFF). Instead, the UEFI bootloader (`BOOTX64.EFI`) queries the UEFI System Configuration Table using the `EFI_ACPI_20_TABLE_GUID` (`8868e871-e4f1-11d3-bc22-0080c73c8881`).

The verified discovery chain is:
1. **RSDP (Root System Description Pointer)**: Discovered at physical address `0x7F77E014`.
   - Signature: `"RSD PTR "` (8 bytes validated).
   - ACPI Revision: 2 (ACPI 2.0+ 64-bit extension validated).
   - Length: 36 bytes.
   - Extended Checksum: Byte-sum equal to `0x00`.
   - 64-bit XSDT Physical Address: `0x7F77E0E8`.
2. **XSDT (Extended System Description Table)**:
   - Signature: `"XSDT"`.
   - Length: 84 bytes (Header: 36 bytes, 6 entries of 8-byte 64-bit pointers).
   - Checksum: Valid (sum of all bytes mod 256 is 0).
3. **FADT (Fixed ACPI Description Table)**:
   - Resolved from XSDT entry 0 at physical address `0x7F778000`.
   - Signature: `"FACP"`.
   - Length: 268 bytes (ACPI 5.0+ FADT format).
4. **DSDT (Differentiated System Description Table)**:
   - Physical address extracted from FADT 64-bit `X_DSDT` field: `0x7F779000`.
   - Signature: `"DSDT"`.
   - Length: 20,448 bytes.

## 3. Checksum Validation Results
All ACPI tables conform to the ACPI specification requirement that the entire table (including header) sums to 0x00 modulo 256.

| Table | Signature | Physical Address | Length | Checksum Status | Verified In |
|---|---|---|---|---|---|
| RSDP | `RSD PTR ` | `0x7F77E014` | 36 B | VALID (0x00) | `bootx64.c`, `acpi64.c` |
| XSDT | `XSDT` | `0x7F77E0E8` | 84 B | VALID (0x00) | `acpi64.c` |
| FADT | `FACP` | `0x7F778000` | 268 B | VALID (0x00) | `acpi64.c` |
| DSDT | `DSDT` | `0x7F779000` | 20448 B | VALID (0x00) | `acpi64.c` |

## 4. Hardware Configuration & QEMU Consistency
- **Firmware**: EDK II OVMF x86-64.
- **ACPI Features Detected**:
  - Hardware Reduced ACPI: False (Full ACPI Hardware Model).
  - Power Button (PWR_PB): Fixed ACPI hardware event supported.
  - Sleep / Status Control: Standard PM1a control block in System I/O space.
