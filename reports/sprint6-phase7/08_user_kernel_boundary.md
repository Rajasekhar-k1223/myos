# ELSEA OS Sprint 6 Phase 7: User-Kernel Boundary & Syscall Subsystem

## 1. Syscall Number Allocation

Fifteen networking system calls were allocated in `src/arch/x86_64/kernel/syscall64.h`:

| Syscall Name | Number | Description |
|--------------|--------|-------------|
| `SYS_SOCKET` | 24 | Allocate a new socket endpoint |
| `SYS_BIND` | 25 | Bind local IP address and port |
| `SYS_LISTEN` | 26 | Set stream socket into listening mode |
| `SYS_ACCEPT` | 27 | Accept incoming connection |
| `SYS_CONNECT` | 28 | Initiate connection to remote endpoint |
| `SYS_SEND` | 29 | Transmit data on connected socket |
| `SYS_RECV` | 30 | Receive data from connected socket |
| `SYS_SENDTO` | 31 | Transmit datagram to specified address |
| `SYS_RECVFROM` | 32 | Receive datagram and capture sender address |
| `SYS_SHUTDOWN` | 33 | Terminate send/receive channels |
| `SYS_GETSOCKNAME` | 34 | Retrieve local address and port |
| `SYS_GETPEERNAME` | 35 | Retrieve remote address and port |
| `SYS_GETSOCKOPT` | 36 | Retrieve socket option values |
| `SYS_SETSOCKOPT` | 37 | Set socket option values |
| `SYS_POLL` | 38 | Poll multiple descriptors for event readiness |

## 2. Argument Decoding & Pointer Validation

All user-supplied memory pointers passed through system call arguments (`addr`, `buf`, `optval`, `fds`) are subject to strict kernel boundary validation:
1. **Null Pointer Check**: `if (!buf) return -EINVAL;`
2. **Canonical & User Range Check**: User addresses must reside below the kernel boundary (`0xFFFF800000000000ULL`). Any address pointing into kernel address space triggers `-EFAULT`.
3. **Descriptor Bounds Check**: File descriptors are validated against `MAX_FDS` (32) and verified that `fds[fd].is_socket == 1` before dispatching to the socket subsystem.
4. **Buffer Length Constraints**: Buffer lengths cannot exceed safe limits (`65536` bytes per transaction) to prevent kernel stack overflows or excessive memory allocations.
