# ELSEA OS – Sprint 7 Phase 0: SMP Readiness & Multi-Core Architecture Report

## 1. Current SMP State in ELSEA OS

In Sprint 5 Phase 3, foundational prerequisites for Symmetric Multiprocessing were laid:
- The **Bootstrap Processor (BSP)** initializes its Local APIC, configures the Spurious interrupt vector (0xFF), sets Task Priority Register (TPR) to 0, and enables the APIC timer.
- The **MADT Parser** traverses all Processor Local APIC entries and records available cores in `smp_topology_t` (`s_smp_topology`).
- In QEMU with `-smp 4`, the kernel logs:
  `[SMP64] Topology initialized: 4 cores detected (4 enabled, BSP APIC ID 0)`

However, all Application Processors (APs) remain halted in firmware wait loops (`cli; hlt`). Multi-core processing is **disabled**.

## 2. Comprehensive Multi-Core Gap Analysis

To bring AP cores online safely without destabilizing the system, ten critical engineering components must be implemented:

```mermaid
flowchart TD
    subgraph Boot["1. Processor Startup"]
        TRAMP["Real-Mode Trampoline<br/>Below 1MB (e.g. 0x8000)"]
        SIPI["INIT - SIPI - SIPI Sequence<br/>via Local APIC ICR"]
        AP_LONG["AP Entry to 64-bit Long Mode<br/>PML4 CR3 Load, EFER.LME"]
    end

    subgraph PerCPU["2. Per-CPU Context & Stacks"]
        GDT_TSS["Per-CPU GDT & TSS<br/>Independent RSP0 & IST Stacks"]
        GS_BASE["IA32_GS_BASE & swapgs<br/>per-CPU State Pointer"]
    end

    subgraph Sync["3. Inter-Processor Synchronization"]
        IPI["Inter-Processor Interrupts (IPI)<br/>TLB Shootdown Vector (0xFE)"]
        SPIN["Interrupt-Safe Spinlocks<br/>pushf; cli; spin; popf"]
    end

    subgraph Scheduler["4. Multiprocessor Scheduling"]
        RUNQ["Per-Core Scheduler Runqueues<br/>or Global Queue with Lock"]
        BAL["Core Affinity & Work Stealing"]
    end

    TRAMP --> SIPI --> AP_LONG
    AP_LONG --> GDT_TSS --> GS_BASE
    GS_BASE --> IPI --> SPIN --> RUNQ --> BAL
```

### Detailed Requirements Breakdown

1. **Real-Mode AP Trampoline (< 1 MB)**:
   - APs wake up in 16-bit Real Mode at an address specified by the SIPI vector: $\text{Vector} \times 4096$ (e.g., Vector `0x08` $\rightarrow$ physical address `0x00008000`).
   - A dedicated 16-bit trampoline must be copied into lower physical memory.
   - The trampoline must enable `CR4.PAE`, load the kernel PML4 pointer into `CR3`, set `EFER.LME`, enable `CR0.PG`, load a temporary 64-bit GDT, and perform a far jump into 64-bit kernel code.

2. **INIT-SIPI-SIPI Inter-Processor Sequence**:
   - The BSP broadcasts or targets each AP's APIC ID via the APIC Interrupt Command Register (ICR):
     - Send `INIT` IPI (Delivery Mode 5, Level Assert).
     - Delay 10 ms.
     - Send `INIT` Deassert.
     - Send first `Start-up IPI (SIPI)` with target page vector (e.g. `0x08`).
     - Delay 200 $\mu$s.
     - Send second `SIPI` if core has not signaled awake.

3. **Per-CPU GDT, TSS, and IST Interrupt Stacks**:
   - Currently, ELSEA OS has **one global GDT** and **one TSS** (`gdt64.c`).
   - When an interrupt occurs on CPU 1 while CPU 0 is also handling an interrupt, sharing a single TSS `RSP0` would cause the stack frames to overwrite each other, causing instant memory corruption and a Triple Fault.
   - **Requirement**: Each core must allocate an independent TSS, independent Double Fault IST stack, and an independent GDT entry.

4. **Per-CPU Data Block & `GS_BASE`**:
   - Modern x86-64 operating systems use `IA32_GS_BASE` (and `IA32_KERNEL_GS_BASE` with `swapgs`) to point to a `cpu_data_t` structure containing `cpu_id`, `current_process`, `interrupt_depth`, and `lapic_id`.

5. **TLB Shootdown Mechanism (IPI Vector 0xFE)**:
   - When a page table entry is modified or unmapped (e.g., during `sys_brk`, `sys_mmap`, process termination, or shared memory mapping), all cores caching that translation must invalidate it.
   - The initiating core must broadcast a TLB shootdown IPI, wait for target cores to execute `invlpg`, and confirm completion before freeing physical page frames.

6. **Kernel Synchronization & Spinlock Safety**:
   - Although `spinlock64.h` exists, many kernel subsystems (process tables, socket tables, memory allocators, network device queues) currently run without spinlock protection under the assumption of single-core execution.
   - Enabling multi-core execution today would immediately result in race conditions, corrupted linked lists, and torn writes.

## 3. SMP Production Readiness Verdict

- **Readiness Status**: **`BLOCKED`**
- **Safe Staging Path**:
  1. Audit and protect all shared kernel global tables with interrupt-safe spinlocks (`pushf; cli; spin_lock; spin_unlock; popf`).
  2. Implement per-CPU TSS and stack allocation.
  3. Write 16-bit AP trampoline and Local APIC ICR delivery routines.
  4. Implement TLB shootdown IPI.
  5. Multi-core must remain strictly gated behind a kernel boot parameter (`smp=off` default) until full stress certification is passed.
