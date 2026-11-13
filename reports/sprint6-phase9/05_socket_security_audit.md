# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Document 05: Socket API & Process Isolation Audit

### 1. Descriptor Lifecycle & Ownership Architecture
In ELSEA OS:
- Each user process maintains an independent file descriptor table `cur->fds[MAX_FD_PER_PROCESS]` (slots 0..31).
- Standard streams (0: stdin, 1: stdout, 2: stderr) are reserved.
- Sockets allocated via `SYS_SOCKET` are tracked in the global `s_sockets[SOCKET_MAX]` (32 slots) in `socket64.c`.
- Each socket records:
  - `s->in_use`: Boolean allocation flag.
  - `s->owner_pid`: Process ID of creator process.
  - `s->state`: Connection state (`INIT`, `BOUND`, `LISTENING`, `CONNECTING`, `CONNECTED`, `DISCONNECTING`, `CLOSED`).

### 2. Audit Findings & Defense Enhancements
1. **Cross-Process Socket Isolation**:
   - *Audit*: `cur->fds[fd]` maps to a global `socket_id`. If an attacker were to forge or manipulate descriptor table entries, or if a child process inherited descriptors without permission, cross-process access could occur.
   - *Hardening*: In `syscall64.c`, every socket syscall (`bind`, `listen`, `accept`, `connect`, `send`, `recv`, `setsockopt`, `getsockopt`, `getsockname`, `getpeername`, `poll`) must explicitly verify:
     ```c
     socket64_t* s = socket64_get(cur->fds[fd].socket_id);
     if (!s || !s->in_use || (cur && s->owner_pid != cur->pid)) {
         return -EBADF; /* Or -EACCES */
     }
     ```
2. **Process Termination Cleanup**:
   - *Audit*: In `process64.c`, both `process64_exit` and `process64_destroy` iterate through `cur->fds` and call `socket64_close_all_for_pid(proc->pid)`.
   - *Verification*: Tests must prove that when a process terminates unexpectedly (e.g., via fatal exception, exit, or kill), all allocated sockets, active TCP TCBs, and buffered UDP datagram queues are completely released without leaking slots in `s_sockets`.
3. **Descriptor Reuse & Stale Descriptor Defense**:
   - *Audit*: Once closed, a socket slot is immediately marked `in_use = false`. A subsequent `socket()` call may reuse the slot index.
   - *Hardening*: Ensure that `socket64_close()` thoroughly resets all socket fields (`memset` or zeroing connection IDs, endpoints, queues, and buffers) before releasing `in_use`.
4. **Buffer Length & User-Space Pointer Checks**:
   - *Audit*: Calls to `send()`, `recv()`, `sendto()`, `recvfrom()` must validate user memory buffers.
   - *Hardening*:
     - User buffers overlapping kernel space (`addr >= 0xFFFF800000000000ULL`) or null page (`addr < 0x1000`) must be rejected with `-EFAULT` (-14).
     - Buffer length parameters must be bounded (`count <= 16MB`, `count >= 0`) to prevent signed integer truncation vulnerabilities.
