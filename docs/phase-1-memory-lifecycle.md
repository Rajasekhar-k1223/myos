# Phase 1 memory and task lifetime rules

This note records the invariants implemented on `phase-1/kernel-stability`.

## Task termination

- `task_exit()` marks the current task `TASK_ZOMBIE`; it does not make the slot reusable.
- The scheduler changes the per-CPU current-task index and CR3 while holding the scheduler lock.
- A reaper selects a zombie only when its CPU field is `-1` and no entry in `current_tasks[]` refers to it.
- The reaper marks the slot `TASK_REAPING`, releases the scheduler lock, releases the private address space, then marks the slot `TASK_DEAD`.
- If address-space teardown fails, the task remains `TASK_ZOMBIE`; its slot is never recycled while its memory ownership is uncertain.
- A task retains its CPU assignment until assembly has switched ESP to the incoming task's stack. The context-switch routine then clears the outgoing task's CPU field before restoring incoming EFLAGS; this prevents another core or the reaper from observing a task as inactive while its old stack is still in use.
- The scheduler releases its lock with local interrupts still disabled during the handoff. The context-switch routine restores the incoming task's saved EFLAGS only after installing the incoming stack.
- Kernel threads share the kernel page directory; that directory is never destroyed by task reaping.
- Task stacks are embedded in their task control blocks, so a slot is not reusable until the old context has stopped executing.

## User address-space teardown

- A process directory owns its private page-table frames and user mappings.
- Kernel page tables shared by pointer with the kernel directory are not freed.
- Every user mapping shared by a directory clone is reference-counted, including read-only mappings.
- Writable mappings shared by fork are marked copy-on-write; read-only mappings remain read-only.
- COW reference-count saturation is fail-stop rather than silently under-counting owners, which could otherwise release a frame still in use.
- A mapping with a positive shared-frame reference count releases one reference. A private PMM-owned user mapping without a shared reference releases its frame directly.
- User mappings marked borrowed (framebuffer/MMIO/DMA and kernel-backed shared-memory segments) are copied verbatim across fork and are never reference-counted or returned to PMM during unmap/reap.
- Shared-memory attach maps the aligned kernel-backed segment into the caller's user mmap window; detach removes the borrowed mapping without freeing the kernel-owned page. Clone preflights all owned user frames before changing parent PTEs.
- Teardown rejects the kernel directory and the currently loaded CR3.
- Fork performs its cross-CPU shootdown outside the scheduler lock, so another CPU can service the IPI instead of spinning with interrupts disabled.
- TLB shootdown waits for bounded ICR delivery and acknowledgements from every other online CPU. A timeout is fail-stop: fork does not continue with potentially stale writable translations.
- An AP enables interrupts before incrementing the online-AP count, and its scheduler timer starts only after publication. A CPU is therefore never counted as a shootdown target before it can receive the IPI.

## User mapping rollback

- `sys_mmap` uses 64-bit size rounding and end-address calculations before allocating frames.
- The mmap allocator rejects ranges outside its reserved window and refuses to replace an existing user mapping.
- If any frame allocation or page mapping fails, every page installed by that call is unmapped and its owned frame is released; `mmap_next` advances only after the complete request succeeds.
- Empty private user page tables are released when their final mapping is removed.
- `sbrk` uses signed 64-bit range validation, rolls back partial growth on allocation failure, and releases whole pages when the break shrinks.

## User syscall buffer validation

- The kernel validates every covered user page before reading a user buffer; range-end calculations use 64-bit arithmetic to reject wraparound.
- Bounded user strings are copied into kernel-owned buffers before filesystem, ELF, or terminal routines consume them.
- Output buffers are accepted only when every covered page is present, user-accessible, and writable at both PDE and PTE levels. Copy-on-write output pages are rejected for now rather than written through shared physical frames; a dedicated COW-aware copy-to-user path remains pending.
- This validation is applied to the hardened file, console, pipe, IPC, socket, event, framebuffer-info, and process-launch syscall paths. Remaining syscall interfaces still require a complete audit.

## ELF load and exec rollback

- A failed ELF load switches back to the previous CR3 before destroying the partially built directory.
- If task creation fails after a successful load, the unused directory is destroyed.
- Successful exec switches to the new directory before releasing the replaced private directory.

## waitpid scheduling

- `TASK_WAITING` is distinct from timed `TASK_SLEEPING`; timer ticks must not wake a waitpid task.
- A waiter relinquishes CPU ownership before scheduling.
- Child exit wakes only tasks in `TASK_WAITING` for that PID.
- Calling waitpid after the child has already entered zombie/reaping state returns immediately.
- Newly created kernel and user tasks record the creating task as their parent; fork records the forking task as the child's parent.
- `waitpid` accepts only a direct child of the calling task; the bounded completion history retains both PID and parent PID so a reaped child remains waitable without exposing another parent's completion.

## Validation status

QEMU boot/SMP runtime tests remain intentionally deferred until the development phase is complete, as requested. The normal build/ISO CI is still expected to run on pushes; no runtime correctness claim is made by this document.


## ELF loading hardening

- Executable input is validated as little-endian ELF32 i386 ET_EXEC before program headers are accessed.
- The program-header table and all file-backed segment ranges are checked with 64-bit arithmetic.
- Images containing PT_DYNAMIC are rejected until dynamic metadata and relocation processing have complete mapped-range and symbol-index validation.
- PT_TLS is limited to one bounded template and is copied into a dedicated per-process TLS mapping.
- Load segments must fit below the reserved user-stack region; the entry point must lie inside an executable load segment.
- Initial argv construction is bounded by the mapped 8 KiB user stack.
- Executables and exec replacements use a clean address space that shares supervisor kernel mappings but does not inherit old user pages.
- PT_LOAD write permissions are applied after segment loading. COW mappings are never made writable by bypassing their reference accounting.

## ELF dynamic-linking support boundary

The current ELF loader accepts validated 32-bit little-endian i386 fixed-address
`ET_EXEC` images. It deliberately rejects images containing `PT_DYNAMIC`.
The previous experimental resolver did not validate dynamic virtual addresses,
symbol-table bounds, string-table offsets, relocation table bounds, or
relocation targets against mapped load segments. Continuing to execute that
path would permit malformed binaries to read or write outside their validated
image. Static executables remain supported; dynamic shared-library loading is
deferred until a complete bounded ELF dynamic-metadata and relocation
implementation is available. Bundled userspace programs are therefore linked
against a static copy of the minimal C runtime, and CI checks that each bundled
ELF executable is ET_EXEC without PT_INTERP or PT_DYNAMIC. This is an explicit
safety boundary, not a claim that dynamic linking is complete.
