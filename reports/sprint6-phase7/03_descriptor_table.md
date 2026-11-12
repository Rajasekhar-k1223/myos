# ELSEA OS Sprint 6 Phase 7: Descriptor Table Management & Process Isolation

## 1. Table Architecture

The kernel manages a global descriptor table bounded to 32 slots (`SOCKET64_MAX = 32`). This static allocation ensures zero heap fragmentation and guarantees deterministic latency during socket creation and teardown.

Each slot tracks:
1. `in_use`: Boolean flag indicating slot occupancy.
2. `id`: Socket identifier matching the table index.
3. `owner_pid`: Process ID of the creating task.
4. `state`: Socket life-cycle state (`SS_UNCONNECTED`, `SS_CONNECTING`, `SS_CONNECTED`, `SS_DISCONNECTING`).

## 2. Allocation & Reclamation Policy

- **Linear Free Search**: `socket64_create()` acquires `s_socket_lock`, scans the table starting from index 0 for `in_use == 0`, and reserves the first available slot.
- **Resource Exhaustion**: If all 32 slots are active, creation fails immediately with `-EMFILE` (Too many open files).
- **Zeroing & Cleanup**: On `socket64_close()`, internal queues, buffers, and protocol associations are released, after which the slot memory is completely zeroed with `memset()`.

## 3. Process Lifetime & Automatic Cleanup

Processes map socket descriptors into their file descriptor table (`proc_fd_t fds[MAX_FDS]` in `process64_t`).

```c
typedef struct proc_fd {
    int in_use;
    int vfs_fd;
    int is_socket;
    int socket_id;
} proc_fd_t;
```

When a process terminates or exits:
1. `process64_destroy()` traverses its open descriptor table and closes all active sockets.
2. In addition, the socket subsystem provides `socket64_close_all_for_pid(pid)` to reclaim any orphaned sockets owned by the terminating task.
3. Associated TCP connections execute graceful `FIN` termination or `RST` if unacknowledged data remains, and UDP ports are unregistered from the transport demultiplexer.
