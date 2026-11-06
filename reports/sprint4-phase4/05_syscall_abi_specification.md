# ELSEA OS – Sprint 4 Phase 4 Report 05
# Native x86-64 System Call ABI Specification & Security Audit

## 1. Executive Summary
ELSEA OS implements a native 64-bit System Call ABI via software interrupt vector 128 (`0x80`) configured with DPL 3 (`0xEE`). The calling convention adheres to AMD64 register passing, provides rigorous user pointer bounds validation, and supports 20 core POSIX-compatible system services.

## 2. System Call ABI Convention
- **Dispatch Mechanism**: `int $0x80`
- **Interrupt Gate**: Vector `128` (`0x80`), Selector `0x08`, Type `0xEE` (Present, DPL 3, 64-bit Interrupt Gate).
- **Register Assignment**:
  - `RAX`: System Call Number (Input) / Return Value (Output)
  - `RDI`: First Argument
  - `RSI`: Second Argument
  - `RDX`: Third Argument
  - `R10`: Fourth Argument
  - `R8`:  Fifth Argument
  - `R9`:  Sixth Argument
- **Preserved Registers**: All standard registers (RBX, RBP, R12–R15) preserved across call.

## 3. Implemented System Calls Matrix

| Number | Name | Signature | Description |
|---|---|---|---|
| 1 | `SYS_EXIT` | `void sys_exit(int code)` | Terminate process and notify parent |
| 2 | `SYS_WRITE` | `int64_t sys_write(int fd, const void* buf, size_t count)` | Write to console or open file |
| 3 | `SYS_READ` | `int64_t sys_read(int fd, void* buf, size_t count)` | Read from open file descriptor |
| 4 | `SYS_OPEN` | `int sys_open(const char* path, int flags)` | Open file with mode flags |
| 5 | `SYS_CLOSE` | `int sys_close(int fd)` | Close open file descriptor |
| 6 | `SYS_SEEK` | `int64_t sys_seek(int fd, int64_t offset, int whence)` | Reposition read/write file offset |
| 7 | `SYS_STAT` | `int sys_stat(const char* path, elsea_stat_t* st)` | Retrieve file metadata |
| 8 | `SYS_READDIR`| `int sys_readdir(const char* path, int idx, elsea_dirent_t* d)` | Read directory entries |
| 9 | `SYS_CREATE` | `int sys_create(const char* path, uint32_t mode)` | Create persistent file |
| 10 | `SYS_UNLINK`| `int sys_unlink(const char* path)` | Remove persistent file |
| 11 | `SYS_MKDIR` | `int sys_mkdir(const char* path)` | Create directory |
| 12 | `SYS_GETPID`| `uint32_t sys_getpid(void)` | Return current process ID |
| 13 | `SYS_GETPPID`| `uint32_t sys_getppid(void)`| Return parent process ID |
| 14 | `SYS_YIELD` | `void sys_yield(void)` | Relinquish remainder of quantum |
| 15 | `SYS_SLEEP` | `void sys_sleep(uint32_t ms)` | Block task for millisecond duration |
| 16 | `SYS_WAIT`  | `int sys_wait(int pid, int* status)` | Wait for child termination and reap |
| 17 | `SYS_EXEC`  | `int sys_exec(const char* path)` | Spawn user process from ELF64 binary |
| 18 | `SYS_UPTIME`| `uint64_t sys_uptime(void)` | Return system uptime in milliseconds |
| 19 | `SYS_CLEAR` | `void sys_clear(void)` | Clear graphical framebuffer console |
| 20 | `SYS_PS`    | `int sys_ps(elsea_proc_info_t* buf, int max)` | Enumerate active process table |

## 4. Parameter Security & Pointer Validation
The kernel implements `syscall64_validate_user_ptr(const void* ptr, size_t len)`:
1. `ptr != NULL` check.
2. Canonical user memory space lower bound check: `addr >= 0x0000000000400000ULL`.
3. Canonical user memory ceiling check: `addr + len <= 0x0000800000000000ULL`.
4. Integer overflow check: `addr + len >= addr`.
5. Kernel address rejection: Any user attempt to pass pointers pointing to kernel higher half (`0xFFFF800000000000`) or physical identity map immediately fails with `-EFAULT` (`-14`).
6. Invalid syscall numbers are rejected with `-ENOSYS` (`-38`).

## 5. Verification Results
- **Test D (Syscall Vector 128)**: PASSED.
- **Test E (Console Write)**: PASSED.
- **Test F (VFS Syscalls)**: PASSED.
- **Test J (Syscall Parameter & Security Validation)**: PASSED. Rejected NULL pointers, rejected kernel pointers, rejected unknown syscalls.

