# Sprint 4 Phase 4.1 – Report 03: System Call Security & Safe Copy Infrastructure

## 1. Executive Summary

This report documents the security audit and hardening of the native x86-64 System Call Gateway (Vector 128 / `int $0x80`). In previous phases, untrusted user-space pointers were directly dereferenced in system call handlers after performing only trivial range checks. 

In Phase 4.1, all direct pointer dereferences were eliminated. The kernel now mediates all user-space memory access through safe copy helpers backed by active 4-level page-table verification.

---

## 2. Safe Copy Architecture

Untrusted userspace buffers cannot be trusted to be mapped, writable, or non-malicious. Direct kernel dereferencing can cause kernel page faults, information leaks, or arbitrary memory corruption.

### Safe Copy Primitives

```
+-------------------------------------------------------------------------+
|                  Safe Kernel Copy Infrastructure                        |
+-------------------------------------------------------------------------+
|                                                                         |
|  1. copy_from_user64(dst, user_src, len)                                |
|     - Verifies entire [user_src, user_src+len) in user range            |
|     - Walks active PML4 -> PDPT -> PD -> PT for every 4 KiB page        |
|     - Ensures PRESENT=1 and USER=1 at all paging levels                 |
|     - Returns 0 on success, -EFAULT (-14) on any violation              |
|                                                                         |
|  2. copy_to_user64(user_dst, src, len)                                  |
|     - Walks active PML4 -> PDPT -> PD -> PT for every 4 KiB page        |
|     - Ensures PRESENT=1, USER=1, and WRITABLE=1 at all paging levels    |
|     - Copies kernel data to user space safely via memcpy                |
|     - Returns 0 on success, -EFAULT (-14) on any violation              |
|                                                                         |
|  3. copy_user_string64(dst, user_src, max_len)                          |
|     - Bounded copy checking page permissions at 4 KiB boundaries       |
|     - Enforces null-termination within max_len                          |
|     - Returns string length on success, -EFAULT (-14) on violation      |
+-------------------------------------------------------------------------+
```

---

## 3. Syscall Handler Audit & Remediation

All 20 system calls were audited and hardened:

| Syscall | Function | Buffer / Security Handling | Return on Error |
|---|---|---|---|
| `SYS_EXIT` (1) | Terminate task | Validates PID; triggers kernel panic if called on PID 1 | N/A |
| `SYS_WRITE` (2) | Output to fd | Safe chunked `copy_from_user64()`; validates fd | `-EFAULT`, `-EBADF` |
| `SYS_READ` (3) | Input from fd | Safe chunked `copy_to_user64()`; validates fd and write perm | `-EFAULT`, `-EBADF` |
| `SYS_OPEN` (4) | Open VFS node | Bounded `copy_user_string64()`; resolves canonical path | `-EFAULT`, `-ENOENT`, `-EMFILE` |
| `SYS_CLOSE` (5) | Close fd | Validates fd ownership and boundary | `-EBADF` |
| `SYS_SEEK` (6) | Offset seek | Stubbed | 0 |
| `SYS_STAT` (7) | Inode metadata | Bounded path copy; safe `copy_to_user64()` for `elsea_stat_t` | `-EFAULT`, `-ENOENT` |
| `SYS_READDIR` (8)| Directory list | Bounded path copy; safe `copy_to_user64()` for `elsea_dirent_t`| `-EFAULT`, `-1` |
| `SYS_CREATE` (9)| Create file | Bounded path copy; allocates fd safely | `-EFAULT`, `-EMFILE` |
| `SYS_UNLINK` (10)| Delete file | Bounded path copy; unlinks node | `-EFAULT`, `-ENOENT` |
| `SYS_MKDIR` (11)| Make directory | Bounded path copy; validates VFS path | `-EFAULT` |
| `SYS_GETPID` (12)| Read PID | Direct register return | PID |
| `SYS_GETPPID` (13)| Read PPID | Direct register return | PPID |
| `SYS_YIELD` (14)| Voluntary yield| Switches context via scheduler | 0 |
| `SYS_SLEEP` (15)| Timed sleep | Converts ms to timer ticks; sets `TASK_BLOCKED` | 0 |
| `SYS_WAIT` (16)| Child wait | Safe `copy_to_user64()` for status integer; reaps zombie | `-EFAULT`, `-ECHILD`, `-EAGAIN` |
| `SYS_EXEC` (17)| Spawn ELF64 | Bounded path copy; calls hardened `elf64_load()` | `-EFAULT`, `-1` |
| `SYS_UPTIME` (18)| Clock uptime | Returns millisecond timer counter | Ticks |
| `SYS_CLEAR` (19)| Clear screen | Clears GOP framebuffer surface | 0 |
| `SYS_PS` (20)| Process table | Validates max entries; safe `copy_to_user64()` for proc info | `-EFAULT`, `-EINVAL` |

---

## 4. Verification Evidence

In-kernel Test 04 (`userspace_tests64.c`):
- `[PASS]` NULL pointer buffer returns `-EFAULT` (-14).
- `[PASS]` Kernel pointer buffer (`0xFFFFFFFF80000000`) returns `-EFAULT` (-14).
- `[PASS]` Unmapped user address (`0x0000700000000000`) returns `-EFAULT` (-14).
- `[PASS]` Integer overflow address (`0xFFFFFFFFFFFFFFF0 + 32`) returns `-EFAULT` (-14).
- `[PASS]` Invalid file descriptor (`999`) returns `-EBADF` (-9).
- `[PASS]` Out-of-range syscall (`9999`) returns `-ENOSYS` (-38).

