# ELSEA OS – Sprint 5 Phase 9: Report 04
# CPU, Memory & APIC Subsystem Validation

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems Covered:** Long Mode, PMM64, VMM64, Local APIC, IOAPIC, High-Precision Timer  

---

## 1. Executive Summary

ELSEA OS has completely transitioned from legacy 32-bit x86/BIOS interrupt mechanisms (8259 PIC, 8254 PIT) to modern native 64-bit interrupt and memory management architectures:
1. **Paging:** 4-level paging (`PML4` -> `PDPT` -> `PD` -> `PT`) with NX bit protection.
2. **Interrupt Controllers:** ACPI MADT-discovered Local APIC and IOAPIC.
3. **Timer:** Local APIC timer calibrated against high-precision reference (HPET) running at 100 Hz.
4. **Legacy Disablement:** Hardware 8259 PIC fully masked; legacy 8254 PIT halted.

---

## 2. Memory Architecture (PMM64 & VMM64)

### 2.1 Physical Memory Manager (`pmm64.c`)
- **Bitmap Allocation:** Uses a 1-bit-per-4KB-frame bitmap tracking available physical memory.
- **Physical Exclusions:** Preserves physical pages `< 16 MiB` (real-mode IVT, BDA, kernel code), ACPI NVS tables, and firmware runtime memory.
- **Alignment:** Provides `pmm64_alloc_frames_aligned()` supporting powers-of-two alignment up to 64 KiB for DMA structures.

### 2.2 Virtual Memory Manager (`vmm64.c`)
- **Canonical Address Layout:**
  - `0x0000000000000000 - 0x00007FFFFFFFFFFF`: Userspace Ring 3 memory (256 TiB).
  - `0xFFFF800000000000 - 0xFFFFFF7FFFFFFFFF`: Kernel Identity & Physical Direct Map.
  - `0xFFFFFF8000000000 - 0xFFFFFFFFFFFFFFFF`: Dynamic Kernel MMIO space (512 GiB).
- **Page Fault Handler:** Catches CR2 violations, verifies page permissions, and enforces Ring 3 write / execute-disable restrictions.

---

## 3. Local APIC & IOAPIC Architecture

### 3.1 Local APIC (`apic64.c`)
- **Base MMIO Address:** Located at `0xFEE00000` via ACPI MADT.
- **Mapping:** Mapped uncached (`PAGE_PWT | PAGE_PCD`) into dynamic MMIO virtual space.
- **Spurious Interrupt Register:** Configured to Vector `0xFF` with Software Enable bit 8 asserted (`0x1FF`).
- **Task Priority Register (TPR):** Initialized to `0x00` (all interrupt priority levels accepted).
- **Error Vector:** Configured to Vector `0xFE`.

### 3.2 IOAPIC (`ioapic64.c`)
- **Base MMIO Address:** Retrieved from MADT (`0xFEC00000`).
- **Redirection Table:** 24 hardware interrupt redirection entries configured:
  - ISA IRQ 0 (Timer): Routed via MADT Interrupt Source Override (ISO) to GSI 2.
  - ISA IRQ 1 (Keyboard): Routed to Vector 33 (`0x21`).
  - ISA IRQ 12 (Mouse): Routed to Vector 44 (`0x2C`).
  - Destination: BSP APIC ID `0`, physical delivery mode, edge-triggered, active-high.

---

## 4. Local APIC Timer Calibration & Preemption

### 4.1 Calibration Protocol (`lapic_timer64.c`)
1. Reads initial HPET or PIT reference counter.
2. Programs Local APIC Initial Count Register to `0xFFFFFFFF` with divide-by-16 configuration.
3. Waits for calibrated 10 ms quantum using the reference clock.
4. Computes CPU bus clock ticks per 10 ms:
   $$\text{Ticks per 100 Hz} = \text{Initial Count} - \text{Current Count}$$
5. Programs Local APIC Timer to **Periodic Mode** on Vector `0x40` (64).

### 4.2 Legacy 8259 PIC Masking
To prevent phantom or spurious interrupts from legacy hardware:
- Port `0x21` (Master PIC Data) set to `0xFF`.
- Port `0xA1` (Slave PIC Data) set to `0xFF`.
- **Exclusivity:** Exactly one active timer source ticks the preemptive scheduler (`lapic_timer_handler`).

---

## 5. Verification Results

| Test ID | Subsystem | Description | Result |
| :--- | :--- | :--- | :--- |
| `APIC-01` | LAPIC | MMIO Base Mapping & Enablement | **PASS** |
| `APIC-02` | LAPIC | Spurious Vector 0xFF & Software Enable (0x1FF) | **PASS** |
| `APIC-03` | LAPIC | Task Priority Register TPR = 0 | **PASS** |
| `IOAPIC-01` | IOAPIC | MMIO Mapping & 24 Redirection Table Entries | **PASS** |
| `IOAPIC-02` | IOAPIC | MADT Interrupt Source Override (IRQ0 -> GSI2) | **PASS** |
| `IOAPIC-03` | IOAPIC | Core Device IRQ Routing (KBD Vector 33, Mouse 44) | **PASS** |
| `TIMER-01` | Timer | High-Precision HPET Calibration | **PASS** |
| `TIMER-02` | Timer | Periodic 100 Hz Mode (Vector 0x40, 10 ms) | **PASS** |
| `PIC-01` | Legacy | Complete Hardware Masking (Ports 0x21/0xA1 = 0xFF) | **PASS** |
| `PIC-02` | Scheduler | Single Timer Source Exclusivity | **PASS** |
| `SMP-01` | MADT | Multi-Core MADT Parsing (APIC IDs 0..3) | **PASS** |
