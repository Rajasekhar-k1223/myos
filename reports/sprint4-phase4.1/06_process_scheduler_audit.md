# Sprint 4 Phase 4.1 – Report 06: Process Lifecycle, Scheduler & Resource Accounting

## 1. Executive Summary

This report examines process lifecycle management (`process64.c`), preemptive round-robin scheduling (`scheduler64.c`), and hardware interrupt preemption (`pit64.c`) under stress testing.

---

## 2. Process State Machine & Lifecycle

The process manager maintains a statically bounded table of up to 16 process control blocks (`g_process_table`). The states and allowed transitions are:

```
[ UNUSED ] 
    |
    v (process64_create_user)
[ CREATED ] 
    |
    v
[ READY ] <=======> [ RUNNING ]
    |                    |
    | (sys_sleep/wait)   | (process64_exit)
    v                    v
[ BLOCKED ]         [ ZOMBIE ]
                         |
                         v (sys_wait / process64_destroy)
                    [ UNUSED ]
```

### PID Allocation & Reuse
PID allocation is implemented via `allocate_pid()`:
- Loops through candidate IDs between 1 and 32767.
- Checks `g_process_table` for collisions.
- Recycles IDs only after the process is reaped and set to `PROCESS_STATE_UNUSED`.

### Special Process Roles
- **PID 0 (`kernel_idle`)**: Permanent low-power fallback task executing `sti; hlt`. Never exited or destroyed.
- **PID 1 (`/sbin/init.elf`)**: System supervisor. If PID 1 ever exits, the kernel immediately halts with a diagnostic panic rather than leaving orphan processes.

---

## 3. Scheduler Preemption & PIT Timer

- **Timer Hardware**: Intel 8254 PIT Channel 0 operating at 100 Hz (10 ms per tick).
- **Quantum**: 2 ticks (20 ms time slice).
- **Accounting**: Increments `proc->cpu_ticks` on every timer tick.
- **Context Switch**: Triggered upon quantum expiration in `scheduler64_tick()` or voluntarily via `SYS_YIELD` / `SYS_SLEEP`. Updates `g_tss64.rsp0` on every task switch.

---

## 4. Single-Core Constraint Documentation

As specified in Sprint 4 constraints:
- The scheduler is strictly **single-core (UP)**.
- Symmetric Multiprocessing (SMP) is not implemented in this phase.
- All process table operations execute with interrupts disabled or within interrupt handlers, eliminating multi-core lock contention.

