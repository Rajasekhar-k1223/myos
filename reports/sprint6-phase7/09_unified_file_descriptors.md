# ELSEA OS Sprint 6 Phase 7: Unified File Descriptor Architecture

## 1. Unified POSIX File Descriptor Model

In accordance with UNIX / POSIX architectural principles ("everything is a file descriptor"), applications can manipulate network sockets using standard file descriptor system calls:
- `SYS_CLOSE` (5)
- `SYS_READ` (3)
- `SYS_WRITE` (2)

## 2. Process Descriptor Table Integration

Each process structure (`process64_t` in `src/arch/x86_64/kernel/process64.h`) maintains a table of 32 file descriptors (`fds[MAX_FDS]`):
```c
typedef struct proc_fd {
    int in_use;
    int vfs_fd;        /* VFS file descriptor index (if regular file) */
    int is_socket;     /* 1 if socket descriptor, 0 if regular file */
    int socket_id;     /* Kernel socket descriptor ID */
} proc_fd_t;
```

## 3. Multiplexed Syscall Dispatch

- **`sys_close(fd)`**:
  - Checks if `proc->fds[fd].is_socket == 1`.
  - If true, invokes `socket64_close(proc->fds[fd].socket_id)`.
  - If false, invokes `vfs_close(proc->fds[fd].vfs_fd)`.
  - Clears `proc->fds[fd]` entry.

- **`sys_read(fd, buf, count)`**:
  - Checks if `proc->fds[fd].is_socket == 1`.
  - If true, forwards directly to `socket64_recv(proc->fds[fd].socket_id, buf, count, 0)`.
  - If false, executes standard filesystem read.

- **`sys_write(fd, buf, count)`**:
  - Checks if `proc->fds[fd].is_socket == 1`.
  - If true, forwards directly to `socket64_send(proc->fds[fd].socket_id, buf, count, 0)`.
  - If false, executes standard filesystem write.
