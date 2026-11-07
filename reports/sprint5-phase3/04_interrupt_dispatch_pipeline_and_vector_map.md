# ELSEA OS – Sprint 5 Phase 3: Centralized Interrupt Dispatch Pipeline & Vector Map
**Report ID**: `04_interrupt_dispatch_pipeline_and_vector_map.md`  
**Date**: November 7, 2026  
**Subsystem**: IDT64 / Assembly ISR Stubs / Dynamic Dispatcher / EOI Management  
**Status**: COMPLETED & VERIFIED

---

## 1. Architectural Motivation

In the Sprint 4 baseline, the IDT only covered vectors 0–47 and vector 128. Interrupt handlers were hardcoded into a conditional branch structure inside `exceptions64.c`, and EOI was hardcoded to legacy I/O ports `0x20` and `0xA0`.

In Sprint 5 Phase 3, ELSEA OS implements a **centralized, dynamic interrupt dispatch pipeline**:
1. Full 256-vector coverage in `isr64.S` and `idt64.c`.
2. Clean separation between CPU Exceptions (Vectors 0–31), External Hardware Interrupts (32–253), Syscalls (128), and APIC System Vectors (254–255).
3. Dynamic registration table `s_interrupt_handlers[256]` via `interrupt_register()`.
4. Unified, controller-aware EOI management via `interrupt_send_eoi()`.

---

## 2. Complete 256-Vector Architectural Map

```
+---------------+----------------------------------+-----------------------+-------------+
| Vector Range  | Description / Subsystem Assigned | Handler / Function    | EOI Policy  |
+---------------+----------------------------------+-----------------------+-------------+
| 0x00 - 0x1F   | x86-64 Architectural CPU Faults  | exception_handler64   | NEVER       |
|   0x00 (0)    | #DE Divide Error                 | Process exit (SIGFPE) | None        |
|   0x08 (8)    | #DF Double Fault (IST1 stack)    | Panic / Halt          | None        |
|   0x0D (13)   | #GP General Protection Fault     | Security / Fault trap | None        |
|   0x0E (14)   | #PF Page Fault                   | VMM / Process exit    | None        |
| 0x20 - 0x2F   | Legacy PIC / Redirected IOAPIC   | Registered Handlers   | APIC or PIC |
|   0x20 (32)   | Fallback PIT Timer               | scheduler64_tick      | Handled     |
|   0x21 (33)   | PS/2 Keyboard (IRQ 1 / GSI 1)    | kbd64_irq_handler     | Controller  |
|   0x2C (44)   | PS/2 Mouse (IRQ 12 / GSI 12)     | mouse64_irq_handler   | Controller  |
| 0x30 - 0x3F   | Reserved for PCI MSI/MSI-X Lines | Dynamic Registration  | Controller  |
| 0x40 (64)     | Local APIC High-Precision Timer  | apic_timer64_handler  | Sched-EOI   |
| 0x41 - 0x7F   | Future Storage / Network Drivers | Dynamic Registration  | Controller  |
| 0x80 (128)    | Ring 3 System Call Gate (DPL 3)  | syscall64_handler     | NEVER       |
| 0x81 - 0xFD   | Dynamic Device Allocation Pool   | Dynamic Registration  | Controller  |
| 0xFE (254)    | Local APIC Error Vector          | apic64_handle_error   | APIC EOI    |
| 0xFF (255)    | Local APIC Spurious Interrupt    | apic64_handle_spur    | NEVER       |
+---------------+----------------------------------+-----------------------+-------------+
```

---

## 3. Assembly Entry Stub Generation (`isr64.S`)

Every interrupt vector has a dedicated entry stub in `isr64.S`. For architectural exceptions that push an error code (vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, 30), the `ISR_ERRCODE` macro pushes only the vector number. For all other vectors, `ISR_NOERRCODE` pushes a dummy `$0` error code and the vector number:

```assembly
.macro ISR_NOERRCODE num
.global isr\num
isr\num:
    pushq $0            /* Dummy error code */
    pushq $\num         /* Interrupt number */
    jmp isr_common_stub
.endm
```

The common stub saves all 15 general-purpose 64-bit registers (`rax` through `r15`), sets `RDI = RSP` (passing `registers64_t*` according to the AMD64 System V ABI), calls `exception_handler64`, restores all registers, discards the vector and error code (`addq $16, %rsp`), and executes `iretq`.

The read-only pointer table `isr_stub_table[256]` enables `idt64_init()` to populate the full IDT without manual function lists.

---

## 4. Centralized EOI Strategy

The `interrupt_send_eoi(uint8_t vector)` function inspects the active controller:
```c
void interrupt_send_eoi(uint8_t vector) {
    if (apic64_is_active()) {
        apic64_eoi();
    } else {
        if (vector >= 40) {
            outb(0xA0, 0x20); /* Slave PIC */
        }
        outb(0x20, 0x20);     /* Master PIC */
    }
}
```

### Preemption Safety Guarantee:
For timer ticks (`scheduler64_tick`), EOI is issued **before** context switching (`scheduler64_switch`). If a context switch preempts a running process, the APIC interrupt in-service state is already cleared. This prevents APIC interrupt starvation across preemptive context switches.

---

## 5. Verification Results

In automated validation:
- All 256 IDT gates loaded cleanly via `lidt`.
- Zero vector collisions between exceptions, legacy IRQs, APIC timer (`0x40`), syscalls (`0x80`), and spurious (`0xFF`).
- Correct EOI delivery verified across both IOAPIC-delivered keyboard/mouse events and APIC timer ticks.

---
*End of Report 04.*

