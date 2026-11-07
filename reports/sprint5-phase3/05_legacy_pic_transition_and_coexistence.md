# ELSEA OS – Sprint 5 Phase 3: Legacy 8259 PIC Transition & Coexistence
**Report ID**: `05_legacy_pic_transition_and_coexistence.md`  
**Date**: November 7, 2026  
**Subsystem**: Interrupt Management / 8259 PIC Masking / Coexistence / Fallback  
**Status**: COMPLETED & VERIFIED

---

## 1. Objective & Challenge

Modern x86-64 operating systems running on UEFI firmware face a critical hardware transition:
1. Legacy BIOS platforms rely on the dual-8259 PIC (ports `0x20`/`0x21` and `0xA0`/`0xA1`).
2. UEFI Class 3 systems lack 8259 PIC hardware entirely.
3. Prematurely masking the 8259 PIC before the Local APIC and IOAPIC are fully operational causes early kernel hangs.
4. Conversely, leaving the 8259 PIC unmasked alongside the APIC results in duplicate interrupt delivery, spurious vector triggers, and interrupt storms.

ELSEA OS implements a **controlled, phased transition**:
- The legacy PIC remains in place during early boot initialization.
- Once the Local APIC, IOAPIC redirection table, and APIC timer are calibrated and tested, the 8259 PIC is permanently masked.
- If APIC initialization fails, the kernel gracefully falls back to the legacy 8259 PIC.

---

## 2. Controlled Transition Lifecycle

```mermaid
sequenceDiagram
    participant Kernel as Kernel Entry
    participant APIC as Local APIC & IOAPIC
    participant Timer as APIC Timer
    participant PIC as Legacy 8259 PIC
    participant Sched as Scheduler

    Kernel->>APIC: apic64_init() & ioapic64_init()
    APIC-->>Kernel: APIC Verified & Active
    Kernel->>Timer: apic_timer64_init() (Calibrated via HPET/PIT)
    Timer-->>Kernel: Timer Active (100 Hz, Vector 0x40)
    Kernel->>PIC: outb(0x21, 0xFF) & outb(0xA1, 0xFF) (Full Mask)
    Note over PIC: Legacy PIC Disabled
    Kernel->>Sched: scheduler64_enable(true)
    Note over Sched: Scheduler driven solely by Local APIC Timer
```

---

## 3. Implementation Protections

### 3.1 Complete PIC Masking
When APIC verification succeeds in `kmain64.c`:
```c
outb(0x21, 0xFF);
outb(0xA1, 0xFF);
serial64_print("[PIC] Legacy 8259 PIC fully masked; native APIC/IOAPIC routing active.\n");
```
Writing `0xFF` to both Master (`0x21`) and Slave (`0xA1`) Interrupt Mask Registers (IMR) blocks all 16 legacy ISA IRQs at the PIC input pins.

### 3.2 Elimination of Re-Unmasking in `ps2_64.c`
Previously, `ps2_64_init()` executed `outb(0x21, inb(0x21) & ~0x06)` to unmask IRQ 1 and IRQ 2. This has been updated to query `apic64_is_active()`:
```c
if (!apic64_is_active()) {
    /* Legacy PIC unmasking only if APIC is inactive */
    uint8_t pic1 = inb(0x21);
    outb(0x21, pic1 & ~0x06);
    io_wait();
    uint8_t pic2 = inb(0xA1);
    outb(0xA1, pic2 & ~0x10);
    io_wait();
} else {
    serial64_print("[PS2_64] APIC active: interrupts routed through IOAPIC (PIC remains masked).\n");
}
```

### 3.3 Elimination of Double-Ticking in `pit64.c`
If `pit64_init()` is invoked when the APIC timer is already running:
```c
void pit64_init(uint32_t hz) {
    if (apic_timer64_is_active()) {
        serial64_print("[PIT64] Local APIC timer active; skipping legacy 8254 PIT initialization.\n");
        return;
    }
    ...
```
This guarantees that **exactly ONE timer source** generates scheduler ticks.

---

## 4. Verification Results

In automated tests:
- `[PASS] PIC-01`: Ports `0x21` and `0xA1` confirmed masked with `0xFF`.
- `[PASS] PIC-02`: Legacy PIT driver successfully skipped re-initialization, ensuring single-timer scheduler tick invariance.

---
*End of Report 05.*

