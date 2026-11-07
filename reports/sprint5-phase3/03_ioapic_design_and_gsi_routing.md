# ELSEA OS – Sprint 5 Phase 3: IOAPIC Design and GSI Routing
**Report ID**: `03_ioapic_design_and_gsi_routing.md`  
**Date**: November 7, 2026  
**Subsystem**: Interrupt Management / IOAPIC / ACPI MADT ISO Resolution  
**Status**: COMPLETED & VERIFIED

---

## 1. Architectural Role of the I/O APIC

The I/O APIC (Input/Output Advanced Programmable Interrupt Controller) receives external hardware interrupts from system buses and peripheral devices, formats them into interrupt messages, and routes them over the system bus to target Local APICs.

In modern UEFI firmware—especially Class 3 UEFI hardware such as the Intel Core Ultra Series 2 (Arrow Lake-H)—the legacy 8259 PIC is either unpopulated or disabled. The I/O APIC is the sole hardware conduit for external device interrupts.

---

## 2. Hardware Architecture & MMIO Access

The I/O APIC uses an indirect addressing mechanism via two 32-bit memory-mapped registers:
- `IOREGSEL` (Offset `0x00`): I/O Register Select Register.
- `IOWIN` (Offset `0x10`): I/O Window Register.

```mermaid
flowchart LR
    Kernel[Kernel Drivers] -->|Write Index to 0x00| IOREGSEL[IOREGSEL Offset 0x00]
    Kernel -->|Read/Write Data to 0x10| IOWIN[IOWIN Offset 0x10]
    IOREGSEL --> Core[IOAPIC Core Logic]
    IOWIN --> Core
    Core --> RedirTable[24 Redirection Table Entries]
```

### IOAPIC Controller Discovered:
- **Base Physical Address**: `0x00000000FEC00000` (parsed from ACPI MADT structure).
- **Virtual Address**: `0xFFFFFF8000003000` (mapped with Uncacheable flags via `vmm64_map_mmio`).
- **Hardware ID**: `0`
- **Specification Version**: `0x20`
- **Redirection Capacity**: 24 entries (GSIs 0 through 23).

---

## 3. ACPI MADT Interrupt Source Overrides (ISOs)

In standard PC/AT hardware, legacy ISA interrupts do not map 1:1 to I/O APIC GSIs due to motherboard bus wiring changes made during the transition from dual-8259 cascade to APIC. The ACPI Multiple APIC Description Table (MADT) declares Interrupt Source Overrides (Type 2 records).

ELSEA OS parses all ISO records during ACPI initialization and consults them in `ioapic64_map_isa_irq()`:

| ISA IRQ | Target GSI | Bus | Polarity | Trigger Mode | Purpose |
|:-------:|:----------:|:---:|:--------:|:------------:|:--------|
| `0` | **`2`** | `0` (ISA) | Active High (Conforms) | Edge (Conforms) | Legacy 8254 PIT Timer line redirected to GSI 2 |
| `5` | `5` | `0` (ISA) | Active Low (`Flags=0x0D`) | Level-Triggered | PCI/ISA shared interrupt line |
| `9` | `9` | `0` (ISA) | Active Low (`Flags=0x0D`) | Level-Triggered | ACPI SCI (System Control Interrupt) |
| `10` | `10` | `0` (ISA) | Active Low (`Flags=0x0D`) | Level-Triggered | PCI interrupt routing |
| `11` | `11` | `0` (ISA) | Active Low (`Flags=0x0D`) | Level-Triggered | PCI interrupt routing |

---

## 4. Redirection Table Entry Encoding

Each 64-bit redirection entry consists of two 32-bit registers (`0x10 + 2*i` and `0x11 + 2*i`):

```
Bits 63:56 - Destination APIC ID (e.g. 0 for BSP)
Bits 55:17 - Reserved (0)
Bit 16     - Interrupt Mask (0 = Unmasked, 1 = Masked)
Bit 15     - Trigger Mode (0 = Edge, 1 = Level)
Bit 14     - Remote IRR (Read-Only)
Bit 13     - Interrupt Input Pin Polarity (0 = Active High, 1 = Active Low)
Bit 12     - Delivery Status (0 = Idle, 1 = Send Pending)
Bit 11     - Destination Mode (0 = Physical, 1 = Logical)
Bits 10:8  - Delivery Mode (000 = Fixed)
Bits 7:0   - Interrupt Vector (e.g. 0x21 for Keyboard, 0x2C for Mouse)
```

### Initial Entry State:
During `ioapic64_init()`, all 24 redirection entries are programmed with `IOAPIC_REDTBL_MASK | (32 + i)` and destination `0`, preventing spurious line noise from generating interrupts before driver readiness.

### Active Device Routing in Phase 3:
1. **PS/2 Keyboard (ISA IRQ 1)**:
   - GSI: `1` (Direct mapped, edge-triggered, active high).
   - Vector: `33` (`0x21`).
   - Destination: APIC ID `0` (BSP).
   - Mask: Unmasked (`0`).
2. **PS/2 Mouse (ISA IRQ 12)**:
   - GSI: `12` (Direct mapped, edge-triggered, active high).
   - Vector: `44` (`0x2C`).
   - Destination: APIC ID `0` (BSP).
   - Mask: Unmasked (`0`).
3. **Legacy PIT Timer (ISA IRQ 0 / GSI 2)**:
   - Kept **MASKED** in the I/O APIC redirection table because the high-precision Local APIC timer is the exclusive scheduler time source.

---

## 5. Verification Results

In automated testing (`test_sprint5_phase3_apic.py`):
- `[PASS] IOAPIC-01`: IOAPIC initialized with 24 redirection entries.
- `[PASS] IOAPIC-02`: IOAPIC verification suite 4/4 passed.
- `[PASS] IOAPIC-03`: ISA IRQ 0 mapped to GSI 2 with MADT ISO confirmation.
- `[PASS] IOAPIC-04`: PS/2 Keyboard routed to Vector 33, PS/2 Mouse to Vector 44 on BSP APIC ID 0.

---
*End of Report 03.*

