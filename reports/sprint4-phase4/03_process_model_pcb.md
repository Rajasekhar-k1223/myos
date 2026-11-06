# ELSEA OS – Sprint 4 Phase 4 Report 03
# Native x86-64 Process Model & Process Control Block (PCB) Specification

## 1. Executive Summary
ELSEA OS has implemented a native 64-bit Process Management subsystem (`src/arch/x86_64/kernel/process64.c`, `process64.h`) that maintains a statically-bounded process table, tracks parent-child process relationships, manages lifecycle states, provides isolated virtual memory spaces per process, and allocates per-process file descriptor tables.

## 2. Process Control Block (`process64_t`) Structure

```c
typedef struct process64 {
    uint32_t pid;                 /* Process ID */
    uint32_t ppid;                /* Parent Process ID */
    char name[32];                /* Human-readable process name */
    process_state_t state;        /* Lifecycle state */
    int exit_code;                /* Terminated exit code */
    bool is_user;                 /* True if Ring 3 process */

    uint64_t cr3;                 /* Process PML4 Physical Address */
    uint64_t kernel_stack_base;   /* Allocated 16 KiB kernel stack */
    uint64_t kernel_stack_top;    /* rsp0 configured in TSS64 */
    uint64_t user_stack_top;      /* User space RSP */
    uint64_t entry_point;         /* User entry RIP */

    registers64_t context;        /* Saved CPU register state */

    uint32_t sleep_ticks;         /* Remaining sleep counter */
    uint32_t cpu_ticks;           /* Total CPU time slices executed */

    char cwd[128];                /* Current working directory */
    proc_fd_t fds[MAX_FD_PER_PROCESS]; /* Per-process file table */
} process64_t;
```

## 3. Process Lifecycle States
- **PROCESS_STATE_UNUSED** (`0`): Slot available in process table.
- **PROCESS_STATE_CREATED** (`1`): PCB allocated, memory mapped, awaiting scheduler queue.
- **PROCESS_STATE_READY** (`2`): Eligible for CPU time slice.
- **PROCESS_STATE_RUNNING** (`3`): Currently executing on CPU core.
- **PROCESS_STATE_BLOCKED** (`4`): Waiting on sleep timer or child process event.
- **PROCESS_STATE_TERMINATED** (`5`): Process execution finished.
- **PROCESS_STATE_ZOMBIE** (`6`): Terminated with exit status preserved until parent reaps via `sys_wait()`.

## 4. Key Subsystem Capabilities
1. **Kernel Idle Task (PID 0)**:
   - Initialized at system boot as `kernel_idle`.
   - Executes in Ring 0 with kernel code (`CS=0x08`) and kernel data (`SS=0x10`).
   - Runs a low-power `sti; hlt` idle loop whenever no user processes are ready.
2. **User Process Creation (`process64_create_user`)**:
   - Reads ELF64 binary from VFS.
   - Allocates private 4-level PML4 page table.
   - Maps code, data, BSS, and 64 KiB user stack.
   - Allocates 16 KiB kernel stack for TSS `rsp0`.
   - Initializes Ring 3 context (`CS=0x1B`, `SS=0x23`, `RFLAGS=0x202`).
3. **Graceful Process Termination (`process64_exit`)**:
   - Closes all open file descriptors.
   - Sets state to `PROCESS_STATE_ZOMBIE`.
   - Triggers scheduler context switch to ready processes.
4. **Child Process Reaping (`process64_destroy`)**:
   - Reclaims process table slot when parent reads exit code via `sys_wait()`.

## 5. Verification Results
- **Test G (Process Management & PCB)**: PASSED. Verified process creation, state transitions, PID/PPID hierarchy, and kernel idle fallback.

