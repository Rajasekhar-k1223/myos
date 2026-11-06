# ELSEA OS – Sprint 4 Phase 4 Report 02
# Ring 3 User Mode Transition Mechanics & Privilege Level Management

## 1. Executive Summary
This report details the transition mechanics from Ring 0 (Kernel Mode) to Ring 3 (User Mode) in ELSEA OS 64-bit Long Mode. The implementation uses the hardware `IRETQ` instruction, configuring the hardware Task State Segment (`TSS64.rsp0`), segment selectors, and clearing CPU general registers to prevent kernel information leakage.

## 2. Transition Mechanics via `IRETQ`

### 2.1 Segment Selectors & GDT Configuration
The 64-bit Global Descriptor Table (`gdt64.c`) provides:
- Entry 1 (`0x08`): 64-bit Kernel Code (DPL 0, Access `0x9A`)
- Entry 2 (`0x10`): 64-bit Kernel Data (DPL 0, Access `0x92`)
- Entry 3 (`0x18`): 64-bit User Code (DPL 3, Access `0xFA` -> Selector `0x18 | 3 = 0x1B`)
- Entry 4 (`0x20`): 64-bit User Data (DPL 3, Access `0xF2` -> Selector `0x20 | 3 = 0x23`)
- Entry 5 & 6 (`0x28`): 64-bit TSS Descriptor (16 bytes, loaded via `ltr 0x28`)

### 2.2 Stack Frame Construction
When switching to user space via `ring3_enter64` (`src/arch/x86_64/cpu/ring3.S`), the kernel constructs the required 5-quadword `IRETQ` interrupt return frame on the current kernel stack:

```asm
    /* Format: SS, RSP, RFLAGS, CS, RIP */
    pushq $0x23              /* SS: User Data (Ring 3) */
    pushq %r12               /* RSP: User Stack Pointer */
    pushq $0x202             /* RFLAGS: IF=1 (Interrupts Enabled), Bit 1=1 */
    pushq $0x1B              /* CS: User Code (Ring 3) */
    pushq %r11              /* RIP: User Entry Point */
```

### 2.3 General Register Sanitization
To prevent kernel register values (pointers, return addresses, kernel secrets) from leaking across the privilege boundary into userspace, all 16 general-purpose 64-bit registers (RAX, RBX, RCX, RDX, RSI, RBP, R8–R15) are explicitly cleared via `xorq` before executing `iretq`. The single user argument (if any) is passed in `RDI` as required by the AMD64 ABI.

### 2.4 Kernel Stack (`TSS64.rsp0`) Setup
Before dropping into Ring 3, the kernel updates `g_tss64.rsp0` with the top of the process's allocated 16 KiB kernel stack. When a hardware interrupt, exception, or software syscall occurs while in Ring 3:
1. The CPU automatically switches privilege level to CPL 0.
2. The CPU loads `RSP` from `g_tss64.rsp0`.
3. The CPU pushes `SS`, `RSP`, `RFLAGS`, `CS`, `RIP` onto the kernel stack.
4. The kernel interrupt stub executes safely on an isolated kernel stack.

## 3. Verification & Safety Certification
- **Test C (Ring 3 Transition)**: PASSED. Successfully transitioned to user space with `CS = 0x1B`, `SS = 0x23`, `RFLAGS = 0x202`.
- Cold boot verification confirmed reliable ring transition without CPU triple-faults or segment limit violations.

