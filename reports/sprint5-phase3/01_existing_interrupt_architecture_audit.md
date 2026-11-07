# ELSEA OS – Sprint 5 Phase 3: Existing Interrupt Architecture Audit
**Report ID**: `01_existing_interrupt_architecture_audit.md`  
**Date**: November 7, 2026  
**Subsystem**: Interrupt Management / IDT / PIC / ISR Dispatch  
**Status**: COMPLETED

---

## 1. Executive Summary

This audit assesses the interrupt controller and dispatch architecture present in ELSEA OS 2.0.0-rc1 at the baseline commit `a2d4f84` (branch `feature/elsea-sprint5-phase3-apic-ioapic-timer`). Prior to Sprint 5 Phase 3, ELSEA OS relied exclusively on the legacy Intel 8259 Programmable Interrupt Controller (PIC) and the 8254 Programmable Interval Timer (PIT) for timer ticks and device interrupts in long mode (x86-64).

Modern UEFI Class 3 systems—including the target Intel Core Ultra Series 2 (Arrow Lake-H) platform—do not guarantee 8259 PIC hardware availability or emulation. To ensure bare-metal bootability, predictable low-latency scheduling, and future SMP scalability, ELSEA OS must transition to the native x86-64 Local APIC and IOAPIC architecture while preserving compatibility and preventing vector collisions.

---

## 2. Inventory of Existing Interrupt Components

| Source File | Current Role | Current Implementation & Limitations |
|-------------|--------------|--------------------------------------|
| `src/arch/x86_64/interrupts/idt64.h` | IDT structure & register context definitions | Defines `idt64_entry_t`, `idt64_ptr_t`, and `registers64_t`. Contains only 48 ISR stubs + vector 128. |
| `src/arch/x86_64/interrupts/idt64.c` | IDT table population & `lidt` execution | Fills vectors 0–31 (CPU exceptions) and vectors 32–47 (legacy PIC IRQs). Vector 128 registered with DPL 3. Vectors 48–127 and 129–255 remain unpopulated (zero limit). |
| `src/arch/x86_64/interrupts/isr64.S` | Low-level assembly ISR entry stubs | Generates stubs for vectors 0–47 and 128. Calls `exception_handler64`. Pushes dummy error codes where needed. Lacks entry points for vectors 48–255. |
| `src/arch/x86_64/interrupts/exceptions64.c` | C-level interrupt dispatcher | Monolithic switch/if-else tree handling syscall 128, PIT tick (32), PS/2 keyboard (33), PS/2 mouse (44), and CPU exceptions (0–31). Hardcodes legacy PIC EOI (`outb(0x20, 0x20)`). Lacks dynamic registration or APIC EOI support. |
| `src/arch/x86_64/drivers/pit64.c` | 8254 PIT timer & 8259 PIC remapping | Remaps PIC1/PIC2 to vectors 32–47. Programs PIT Channel 0 for 100 Hz square wave. Unmasks only IRQ 0 on master PIC. |
| `src/arch/x86_64/drivers/ps2_64.c` | PS/2 Keyboard & Mouse driver | Configures PS/2 controller; directly manipulates 8259 PIC masks (`inb(0x21)`, `outb(0x21)`, `inb(0xA1)`, `outb(0xA1)`) to unmask IRQ 1 and IRQ 12. |

---

## 3. Existing Interrupt Vector Allocation

```
+---------------+---------------------------------------------------------+
| Vector Range  | Assignment / Usage in Baseline                          |
+---------------+---------------------------------------------------------+
| 0x00 - 0x1F   | x86-64 Architectural CPU Exceptions (0..31)             |
|   0x00        | #DE Divide Error                                        |
|   0x08        | #DF Double Fault (uses IST1)                            |
|   0x0D        | #GP General Protection Fault (user crash / recovery)     |
|   0x0E        | #PF Page Fault (demand paging / user crash / recovery)  |
| 0x20 - 0x2F   | Legacy 8259 PIC Remapped IRQs (32..47)                  |
|   0x20 (32)   | IRQ 0: PIT Timer (invokes scheduler64_tick)             |
|   0x21 (33)   | IRQ 1: PS/2 Keyboard (invokes kbd64_irq_handler)        |
|   0x2C (44)   | IRQ 12: PS/2 Mouse (invokes mouse64_irq_handler)        |
| 0x30 - 0x7F   | Unmapped / Unhandled                                    |
| 0x80 (128)    | Ring 3 System Call Gate (DPL 3, 0xEE)                   |
| 0x81 - 0xFF   | Unmapped / Unhandled                                    |
+---------------+---------------------------------------------------------+
```

---

## 4. Key Architectural Deficiencies Identified

1. **Incomplete IDT Coverage**:
   Only vectors 0–47 and 128 have stubs. Any unexpected interrupt delivered by firmware, APIC spurious triggers, or MSI/MSI-X devices would trigger a General Protection Fault (#GP) or Double Fault (#DF) due to missing IDT entries.
2. **Hardcoded Legacy PIC Dependencies**:
   Interrupt acknowledge (EOI) logic is embedded directly in `exceptions64.c` as `outb(0x20, 0x20)` and `outb(0xA0, 0x20)`. If APIC is activated without refactoring, interrupts will either not be acknowledged or will hang the system waiting for APIC MMIO EOI (`0xFEE000B0`).
3. **No Support for Interrupt Source Overrides (ISOs)**:
   In ACPI systems, ISA IRQ 0 (timer) is almost always overridden to GSI 2 (active high, edge-triggered). The legacy PIC driver cannot handle GSI remapping.
4. **Coarse-Grained Timer**:
   The 8254 PIT operates via legacy I/O ports (0x40/0x43) with high bus latency (~1 µs per I/O read/write). The Local APIC timer offers sub-nanosecond resolution without I/O bus contention.
5. **No SMP Readiness**:
   The 8259 PIC can only deliver interrupts to a single processor (BSP). Symmetric Multiprocessing (SMP) requires Local APIC and IOAPIC routing.

---

## 5. Architectural Upgrade Strategy

1. **Expand IDT to 256 Entries**:
   Generate assembly ISR stubs for all 256 vectors in `isr64.S`.
2. **Implement Centralized ISR Registration & Dispatch**:
   Introduce a table of handlers `g_interrupt_handlers[256]` with `interrupt_register_handler()` and `interrupt_unregister_handler()`.
3. **Provide Dual-Mode EOI Dispatching**:
   If Local APIC is active, write `0` to APIC MMIO register `0xB0` (except for CPU exceptions, syscalls, and spurious vector `0xFF`). If in fallback mode, issue PIC EOI.
4. **Implement Local APIC & IOAPIC Drivers**:
   - `apic64`: Detect CPUID, parse MSR `0x1B`, map MMIO via `vmm64_map_mmio`, enable spurious vector `0x1FF`, configure TPR and error vector.
   - `ioapic64`: Map IOAPIC MMIO, parse MADT ISOs, route ISA IRQs 1 and 12 to vectors 33 and 44, program redirection table.
5. **Implement Calibrated APIC Timer**:
   Calibrate LAPIC timer against HPET / PIT, program periodic 100 Hz tick on vector `0x40`, and cleanly switch scheduler source from PIT to APIC timer.
6. **Controlled PIC Masking**:
   Mask legacy PIC (`outb(0x21, 0xFF); outb(0xA1, 0xFF)`) only after APIC path is fully validated.

---
*End of Report 01.*

