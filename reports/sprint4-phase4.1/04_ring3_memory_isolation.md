# Sprint 4 Phase 4.1 – Report 04: Ring 3 Virtual Memory Isolation & PML4 Life Cycle

## 1. Executive Summary

This report analyzes virtual memory isolation between Ring 0 (kernel) and Ring 3 (user processes), cross-process memory boundaries, and page-table life-cycle management in ELSEA OS x86-64 long mode.

---

## 2. Paging Hierarchy & Privilege Separation

ELSEA OS implements 4-level paging using PML4 tables:

```
Virtual Address Layout (Canonical 48-bit):
+--------------------------------------------------------------------------+
| 0x0000000000000000 - 0x00000000001FFFFF : Null Guard Page (Unmapped)     |
| 0x0000000000200000 - 0x00000000003FFFFF : User Reserve / Low Guard      |
| 0x0000000000400000 - 0x0000000000800000 : User Code, Data, BSS (.text)   |
| 0x0000000000800000 - 0x00007FFFEFFFFFFF : User Dynamic Allocations      |
| 0x00007FFFEFFFF000 - 0x00007FFFF0000000 : Stack Guard Page (Unmapped)    |
| 0x00007FFFF0000000 - 0x00007FFFF0010000 : User Stack (16 KiB, Top RSP)  |
+--------------------------------------------------------------------------+
| NON-CANONICAL ADDRESS RANGE (Trapped by Hardware #GP)                    |
+--------------------------------------------------------------------------+
| 0xFFFFFFFF80000000 - 0xFFFFFFFFFFFFFFFF : Kernel Space (Higher-Half)     |
+--------------------------------------------------------------------------+
```

### Protection Bit Enforcement
1. **User/Supervisor Bit (U/S, Bit 2)**:
   - For all user pages (`0x400000..` and stack), `PAGE_USER` (U/S = 1) is set on PML4, PDPT, PD, and PT.
   - For all kernel pages (`0xFFFFFFFF80000000..` and physical identity RAM), `PAGE_USER` is strictly 0 (Supervisor only).
   - Any Ring 3 attempt to read or write a supervisor-only page causes an immediate hardware Page Fault (`#PF`) with error code bit 2 set (`U=1`).
2. **Read/Write Bit (R/W, Bit 1)**:
   - Read-only segments (`.text`, `.rodata`) have R/W = 0.
   - Any Ring 3 attempt to write to a read-only page causes an immediate `#PF` with error code bit 1 set (`W=1`).
3. **No-Execute Bit (NX, Bit 63)**:
   - Supported via `EFER.NXE` (CPUID check confirmed). Stack and data pages have NX = 1.
   - Instruction fetching from NX pages causes `#PF` with error code bit 4 set (`I=1`).

---

## 3. Cross-Process Isolation & Address Space Creation

When `process64_create_user()` creates a process:
1. `vmm64_create_pml4()` allocates:
   - A private root PML4 table.
   - A private PDPT (`user_pdpt`) covering `0..512 GiB`.
   - A private PD (`user_pd0`) covering `0..1 GiB`.
2. Identity-mapped kernel entries (`1..4 GiB`) and higher-half mapping (`PML4[511]`) are shared into the table so kernel traps and interrupt handlers can execute uninterrupted.
3. Because each process possesses its own private PDPT and private PD0, private user pages mapped at `0x00400000` reside on distinct physical frames. Process A cannot read or modify Process B's memory.

---

## 4. Page Table Destruction & Frame Leak Prevention

In Phase 4.1, `vmm64_destroy_pml4()` was audited and hardened:
- **Private Entries**: Iterates `user_pd0` and frees privately allocated PTs and user frames (`VMM_FLAG_USER`).
- **Stack Cleanup**: Recursively frees the stack PD, stack PT, and 16 user stack frames.
- **Shared Protection**: Compares `user_pd0[j] != kernel_pd0[j]`. Shared kernel page tables (such as the kernel heap PT at `kernel_pd0[16]`) are strictly preserved.
- **Kernel Stack**: When the PCB is destroyed in `process64_destroy()`, the 4 frames allocated for `proc->kernel_stack_base` are freed back to PMM64.

---

## 5. Automated Verification Evidence

- In-kernel Test 06 (`userspace_tests64.c`):
  - Created isolated process PML4 table.
  - Successfully destroyed PML4 and reclaimed physical frames.
  - Process table count and PMM frame accounting remained perfectly balanced (Zero Leak).

