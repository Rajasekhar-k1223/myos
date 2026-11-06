# ELSEA OS – 64-Bit Interrupt Architecture & Exception Handling Report
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Kernel Core Subsystem Report**
**File References: `src/arch/x86_64/interrupts/idt64.c`, `isr64.S`, `exceptions64.c`**
**Status: Certified / Implemented**

---

## 1. Executive Summary

In x86-64 Long Mode, the Interrupt Descriptor Table (IDT) undergoes major architectural transformations compared to 32-bit protected mode:
1. Each IDT gate expands from 8 bytes to 16 bytes to accommodate full 64-bit target instruction pointers (`RIP`).
2. Hardware task gates are eliminated.
3. The Interrupt Stack Table (IST) is introduced, enabling critical exceptions (such as Double Fault `#DF`) to switch immediately to dedicated stack memory, preventing triple faults.
4. The CPU automatically pushes `SS`, `RSP`, `RFLAGS`, `CS`, and `RIP` on every interrupt or exception, regardless of privilege transitions.

This report documents the implementation of the **ELSEA OS 64-bit Interrupt and Exception Subsystem**.

---

## 2. 64-Bit IDT Descriptor Format

Each descriptor in the 256-entry table spans 16 bytes (128 bits):

```
127                                                              96
+-----------------------------------------------------------------+
|                            Reserved (0)                         |
+-----------------------------------------------------------------+
95                                                               64
+-----------------------------------------------------------------+
|                       Target Offset 63..32                      |
+-----------------------------------------------------------------+
63                               32 31   16 15 14 13 12 11 8 7 3 2 0
+---------------------------------+-------+---+-----+----+---+---+
|       Target Offset 31..16      | P|DPL | 0 | Type|  0 |IST|
+---------------------------------+-------+---+-----+----+---+---+
15                                                                0
+---------------------------------+-------------------------------+
|      Target Segment Selector    |      Target Offset 15..0      |
+---------------------------------+-------------------------------+
```

### Descriptor Attributes:
- **Type:** `0xE` (64-bit Interrupt Gate; disables CPU interrupts on entry).
- **DPL:** `0` (Ring 0 privilege only for hardware exceptions).
- **P (Present):** `1`.
- **Selector:** `0x08` (Kernel Code 64 segment).
- **IST Index:** `0` for standard exceptions; `1` for Double Fault (`#DF`, vector 8).

---

## 3. Assembly Stubs & Register Frame Preservation (`isr64.S`)

Every interrupt vector has an assembly entry stub in `isr64.S`.
- Vectors that do not push a CPU hardware error code (0..7, 9, 15..16, 18..31) push a dummy 64-bit zero (`pushq $0`).
- Vectors that generate hardware error codes (8, 10..14, 17, 21, 29..30) preserve the hardware error code.
- Stubs then push all 15 general-purpose 64-bit registers:
  `R15, R14, R13, R12, R11, R10, R9, R8, RBP, RDI, RSI, RDX, RCX, RBX, RAX`.
- The stack pointer `RSP` is passed in `RDI` as the single parameter to `exception64_dispatch(registers64_t *frame)` in compliance with the System V AMD64 ABI.

### Preserved Stack Structure (`registers64_t`):
```c
typedef struct registers64 {
    /* Pushed by isr64_common */
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;

    /* Interrupt metadata */
    uint64_t vector;
    uint64_t error_code;

    /* Pushed automatically by CPU hardware */
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed)) registers64_t;
```

---

## 4. Double Fault Isolation via IST1

If the kernel stack overflows or an unmapped memory page is accessed during an interrupt dispatch, the CPU attempts to invoke the Double Fault handler (`#DF`, Vector 8). If the handler relies on the faulted stack, an unrecoverable **Triple Fault** immediately resets the system.

ELSEA OS configures gate 8 with `IST = 1`:
```c
idt64_set_gate(8, (uint64_t)isr8, 0x08, IDT64_GATE_INTERRUPT, 0, 1 /* IST1 */);
```
When `#DF` occurs, the CPU automatically loads `RSP` from `g_tss64.ist1`, switching to a pristine 16 KiB stack reserved solely for double faults. This guarantees deterministic error logging and clean panic reporting.

---

## 5. Page Fault Handling & Deterministic Recovery (Test H)

The Page Fault handler (Vector 14) reads the faulted linear address from `CR2` and decodes the error code bitmask:
- Bit 0 (`P`): `0 = Non-present page`, `1 = Page protection violation`.
- Bit 1 (`W/R`): `0 = Read access`, `1 = Write access`.
- Bit 2 (`U/S`): `0 = Kernel mode access`, `1 = User mode access`.
- Bit 3 (`RSVD`): `1 = Reserved bit violation in PTE`.
- Bit 4 (`I/D`): `1 = Instruction fetch violation (NX bit enforced)`.

### Test H: Controlled Fault & Recovery
To prove exception handler stability without crashing the OS, Test H performs a deterministic verification sequence:
1. Allocates and maps a test page at virtual address `0x0000700000000000`.
2. Writes a known canary value (`0x123456789ABCDEF0`).
3. Explicitly unmaps the page and flushes the TLB (`invlpg`).
4. Registers an expected test address in the `#PF` dispatcher (`g_test_pf_expected_cr2 = 0x0000700000000000`).
5. Intentionally reads the unmapped address via volatile pointer dereference.
6. The CPU raises Vector 14.
7. The dispatcher intercepts the fault, matches `CR2`, remaps the missing page on demand, and returns from interrupt (`iretq`).
8. Execution resumes seamlessly at the next instruction.

```
[TEST-H] Initiating deliberate Page Fault verification test...
[TEST-H] Mapped test page at 0x0x0000700000000000, wrote value: 0x0x123456789ABCDEF0
[TEST-H] Unmapped test page at 0x0x0000700000000000. Preparing to trigger #PF...
[PF-TEST] Caught expected page fault! CR2: 0x0x0000700000000000, Error Code: 0x0x0000000000000000, RIP: 0x0x000000000100293E
[TEST-H] SUCCESS: Page fault correctly caught, handled, and recovered!
```
The test passed with zero regressions.

