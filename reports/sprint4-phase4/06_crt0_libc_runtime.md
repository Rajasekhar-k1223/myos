# ELSEA OS – Sprint 4 Phase 4 Report 06
# Minimal 64-Bit C Runtime (`crt0_64.S`) & Userspace Standard Library

## 1. Executive Summary
This report presents the implementation of the minimal userspace runtime environment for ELSEA OS 64-bit applications (`src/user64/`). It includes the initial process entry stub (`crt0_64.S`), the userspace library interface (`libelsea64.h`), and standard runtime helpers (`libelsea64.c`).

## 2. Process Startup Stub (`crt0_64.S`)
When a 64-bit user binary begins execution, the entry point is `_start`. The assembly stub:
1. Aligns the stack to 16 bytes: `andq $-16, %rsp` (System V AMD64 ABI compliance).
2. Clears arguments: `xorq %rdi, %rdi; xorq %rsi, %rsi`.
3. Calls the application's `main(0, NULL)` function.
4. Passes the integer return code from `main` in `RDI` directly into `sys_exit(code)`.
5. Executes `hlt` in a loop as a trap if `sys_exit` somehow returns.

## 3. Userspace Standard Library (`libelsea64`)
The library provides:
- **Assembly Syscall Wrappers**:
  - `syscall0(num)`: System calls with 0 parameters.
  - `syscall1(num, arg1)`: System calls with 1 parameter.
  - `syscall2(num, arg1, arg2)`: System calls with 2 parameters.
  - `syscall3(num, arg1, arg2, arg3)`: System calls with 3 parameters.
- **I/O Functions**:
  - `print(str)`: Writes string to standard output (fd 1).
  - `println(str)`: Writes string followed by newline.
  - `printf(fmt, ...)`: Formatted output supporting `%s`, `%d`, `%u`, `%x`, `%c`, `%` with field widths and left-alignment (`%-20s`, `%-4d`).
- **String Helpers**: `strlen`, `strcmp`, `strncmp`, `strcpy`, `strncpy`.
- **Memory Helpers**: `memset`, `memcpy`.

## 4. Compilation & Linker Script (`user64.ld`)
User programs are built freestanding without host glibc:
- Compiler flags: `-m64 -ffreestanding -fno-pie -fno-stack-protector`
- Linker script (`user64.ld`):
  - Base address: `0x00400000` (4 MiB)
  - Output format: Static ELF64 (`elf_x86_64`)
  - Section layout: `.text` (4K align), `.rodata` (4K align), `.data` (4K align), `.bss` (4K align). Discards `.note`, `.comment`, `.eh_frame`.

## 5. Verification
- Compiled and linked `init64.elf` and `sh64.elf` without host dependencies.
- Verified binary structure with `file` and `readelf -l`.
- Verified runtime execution and clean termination without stack corruption or memory leaks.

