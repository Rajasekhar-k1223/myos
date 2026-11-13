# ELSEA OS – Sprint 7 Phase 2 Engineering Report 03
# FADT Generic Address Structure (GAS) Architecture

## 1. Overview
The ACPI Fixed ACPI Description Table (FADT) provides 64-bit Generic Address Structures (GAS) describing hardware register locations across diverse address spaces. In ACPI 2.0+, 64-bit GAS entries (`X_PM1a_CNT_BLK`, `X_PM1b_CNT_BLK`, `RESET_REG`) supersede legacy 32-bit I/O-only fields (`PM1a_CNT_BLK`, `PM1b_CNT_BLK`).

## 2. GAS Data Structure Definition
The GAS structure is standardized as follows (12 bytes):
```c
typedef struct __attribute__((packed)) {
    uint8_t  address_space; // 0=System Memory (MMIO), 1=System I/O, 2=PCI Config
    uint8_t  bit_width;     // Bit width of register
    uint8_t  bit_offset;    // Bit offset
    uint8_t  access_size;   // Access size: 1=byte, 2=word, 3=dword, 4=qword
    uint64_t address;       // 64-bit physical address or 16-bit I/O port
} acpi_gas_t;
```

## 3. FADT Register Resolution Logic
In `src/arch/x86_64/drivers/acpi64.c`, the parser extracts register descriptors with automatic fallback:
1. **PM1a Control Block**:
   - Check `X_PM1a_CNT_BLK` (GAS at offset 148).
   - If `address != 0` and `address_space == 1` (System I/O), assign port `(uint16_t)gas.address`.
   - If `X_PM1a_CNT_BLK` is zero or unsupported, fall back to legacy 32-bit `PM1a_CNT_BLK` at offset 64.
2. **PM1b Control Block**:
   - Check `X_PM1b_CNT_BLK` (GAS at offset 160).
   - If non-zero and System I/O, assign port `(uint16_t)gas.address`.
   - Otherwise fall back to legacy `PM1b_CNT_BLK` at offset 68.
3. **Reset Register (`RESET_REG`)**:
   - Check GAS at offset 116.
   - Extract `RESET_VALUE` at offset 128.
   - If `RESET_REG.address != 0` and bit 2 of `flags` (offset 112) is set, enable ACPI reset.

## 4. Live Verification Data in QEMU OVMF
```
[ACPI64] FADT: PM1a_CNT_BLK=0xB004 (GAS space 1), PM1b_CNT_BLK=0x0000
[ACPI64] Reset Register: addr=0x00000000 space=0 val=0x00
```
- Primary PM1a register: I/O Port `0xB004`, Space: System I/O (`1`).
- Secondary PM1b register: `0x0000` (Unused in single-chipset QEMU configuration).
- Hardware Reset: Firmware does not describe custom reset register in FADT; automatically activates fallback hierarchy (PCI port 0xCF9).
