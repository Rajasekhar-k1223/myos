# ELSEA OS – Sprint 4 Phase 4 Report 04
# Preemptive Round-Robin Scheduler & PIT Timer Preemption

## 1. Executive Summary
ELSEA OS features a preemptive Round-Robin scheduler (`src/arch/x86_64/kernel/scheduler64.c`, `scheduler64.h`) driven by the Programmable Interval Timer (PIT Channel 0) operating at 100 Hz. The scheduler enforces a 20 ms quantum time-slice per process, provides sleep counter decrementation, cooperative yielding, and automatic fallback to the kernel idle thread.

## 2. Scheduler Architecture & Timing Model

### 2.1 Hardware Timer Configuration (`pit64.c`)
- Legacy 8259 PIC remapped: Master to Vector 32 (`0x20`), Slave to Vector 40 (`0x28`).
- IRQ 0 unmasked on Master PIC (`0xFE`).
- PIT Channel 0 programmed in Mode 3 (Square Wave Generator) at 100 Hz with divisor:
  $$\text{Divisor} = \frac{1193182}{100} = 11931$$
- Timer interrupt occurs every 10 ms.

### 2.2 Quantum & Time-Slice Enforcement
- `TIME_SLICE_TICKS = 2` (equivalent to 20 ms per scheduling quantum).
- On each timer interrupt (Vector 32):
  1. Interrupt stub `isr32` executes and calls `exception_handler64`.
  2. Master PIC EOI (`outb(0x20, 0x20)`) is acknowledged immediately.
  3. Global uptime tick counter `g_uptime_ticks` increments by 1.
  4. Sleeping processes (`PROCESS_STATE_BLOCKED`) with `sleep_ticks > 0` are decremented; when counter reaches 0, process state transitions to `PROCESS_STATE_READY`.
  5. The active process `cpu_ticks` is incremented.
  6. The active process time-slice counter is decremented:
     ```c
     if (--g_time_slice_remaining <= 0) {
         scheduler64_switch(regs);
     }
     ```

### 2.3 Context Switching Mechanics
During `scheduler64_switch(registers64_t* regs)`:
1. If the current process was `PROCESS_STATE_RUNNING`, its state is updated to `PROCESS_STATE_READY`.
2. The current register state `*regs` is preserved into `current->context`.
3. The process table is scanned in round-robin order `(curr_idx + i) % MAX_PROCESSES` for the next process with `state == PROCESS_STATE_READY`.
4. If no user process is ready, `next` defaults to `kernel_idle` (PID 0).
5. The chosen process state is set to `PROCESS_STATE_RUNNING`.
6. TSS kernel stack pointer is updated: `gdt64_set_kernel_stack(next->kernel_stack_top)`.
7. Page table root is switched if necessary: `if (next->cr3 != read_cr3()) write_cr3(next->cr3)`.
8. Next process registers are copied into `*regs`.
9. When `isr_common_stub` pops registers and executes `iretq`, the CPU resumes execution directly in the target process.

## 3. Verification Results
- **Test H (Round-Robin Scheduler)**: PASSED. Quantum time slices, task queue scanning, and state transitions verified.
- **Test I (Timer Preemption & Quantum Accounting)**: PASSED. PIT Vector 32 timer ticks confirmed at 100 Hz, uptime tracking verified, and preemptive context switching observed between `init.elf` (PID 1) and `sh64.elf` (PID 2).

