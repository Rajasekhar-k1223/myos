# Sprint 4 Phase 4.1 – Report 05: Exception Trapping & Fault Containment

## 1. Executive Summary

This report documents the exception handling architecture and fault-containment mechanisms audited in `exceptions64.c` and `idt64.c`.

Prior to this sprint, an exception in a user-mode process that was not explicitly `#GP` (13) or `#PF` (14) would trigger a fatal kernel panic and halt the entire CPU. In Phase 4.1, the exception dispatcher was refactored to cleanly distinguish between Ring 0 (kernel) and Ring 3 (user) faults across all exception vectors.

---

## 2. Kernel vs. User Fault Discrimination

CPU privilege level at the time of an interrupt is determined by the Code Segment register (`regs->cs`):
- `(regs->cs & 3) == 3` (or `regs->cs == 0x1B`): Exception occurred in **Ring 3 (User Space)**.
- `(regs->cs & 3) == 0` (or `regs->cs == 0x08`): Exception occurred in **Ring 0 (Kernel Space)**.

```mermaid
flowchart TD
    FAULT["CPU Exception / Interrupt"] --> CSCHECK{"Check (regs->cs & 3)"}
    CSCHECK -->|"RPL == 0 (Kernel Mode)"| KP["KERNEL PANIC\nLog Registers & Halt CPU"]
    CSCHECK -->|"RPL == 3 (User Mode)"| LOG["Log Faulting PID, RIP, CR2, Vector"]
    LOG --> TERM["process64_exit(128 + vector)\nReclaim Resources"]
    TERM --> SWITCH["scheduler64_switch(regs)\nSchedule Next Ready Task"]
    SWITCH --> RUN["Kernel Remains 100% Operational"]
```

---

## 3. Exception Vector Handling Policy

| Vector | Exception Name | Ring 3 Handling | Ring 0 Handling | Exit Code |
|---|---|---|---|---|
| 0 | Divide-by-Zero (`#DE`) | Logged & terminated | Kernel Panic | 136 (SIGFPE) |
| 6 | Invalid Opcode (`#UD`) | Logged & terminated | Kernel Panic | 132 (SIGILL) |
| 13 | General Protection (`#GP`) | Logged & terminated | Kernel Panic | 132 (SIGILL) |
| 14 | Page Fault (`#PF`) | Logged with CR2 & terminated | Kernel Panic | 139 (SIGSEGV) |
| 0..31 | Other Exceptions | Logged & terminated | Kernel Panic | `128 + int_no` |

---

## 4. Privilege Escalation Prevention

Ring 3 instructions attempting to alter CPU state are trapped by hardware before execution:
1. `cli` / `sti`: Generates `#GP` (Vector 13, DPL 3 violation). Trapped, logged, process terminated.
2. `hlt`: Generates `#GP`. Trapped and terminated.
3. `lidt` / `lgdt`: Generates `#GP`. Trapped and terminated.
4. `mov %cr3, %rax` / `mov %rax, %cr3`: Generates `#GP`. Trapped and terminated.
5. In all cases, the kernel state is untouched and unrelated tasks continue executing.

