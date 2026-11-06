# Sprint 4 Phase 4.1 – Report 02: ELF64 Loader Hardening & Validation

## 1. Executive Summary

The ELF64 executable loader (`elf64.c`, `elf64.h`) is the primary gatekeeper for executing untrusted userspace binaries in ELSEA OS. In this hardening sprint, the loader underwent a comprehensive audit and implementation hardening against malformed binaries, integer overflows, non-canonical virtual addresses, and privilege boundary violations.

---

## 2. Hardened Validation Rules

Every binary loaded via `elf64_load()` or inspected via `elf64_validate()` must strictly satisfy the following criteria:

```
+-------------------------------------------------------------------------+
|                  ELF64 Binary Validation Pipeline                       |
+-------------------------------------------------------------------------+
|  1. ELF Identification:                                                 |
|     - Magic: "\x7FELF" (0x464C457F)                                     |
|     - Class: ELFCLASS64 (2) [32-bit ELF rejected]                       |
|     - Data:  ELFDATA2LSB (1) [Big-endian rejected]                      |
|     - Version: EV_CURRENT (1)                                           |
|                                                                         |
|  2. Architecture & File Header:                                         |
|     - Machine: EM_X86_64 (62 / 0x3E)                                    |
|     - Type: ET_EXEC (2) [Dynamic binaries & relocations rejected]       |
|     - Header sizes: ehsize >= sizeof(Elf64_Ehdr), phentsize >= 56       |
|     - Program headers count: 0 < phnum <= 64                            |
|     - Table bounds: phoff + (phnum * phentsize) <= file_size            |
|                                                                         |
|  3. Program Header (PT_LOAD) Constraints:                               |
|     - Unsupported types: Reject PT_DYNAMIC, PT_INTERP                  |
|     - W^X Policy: Segments cannot be both PF_W and PF_X                 |
|     - Size constraint: p_filesz <= p_memsz                              |
|     - File boundary: p_offset + p_filesz <= file_size                   |
|     - Canonical user address: 0x00200000 <= p_vaddr < 0x7FFFF0000000    |
|     - Virtual address overflow: p_vaddr + p_memsz >= p_vaddr            |
|     - Overlap check: Distinct PT_LOAD segments cannot collide           |
|                                                                         |
|  4. Execution Entry Point:                                              |
|     - e_entry must fall strictly inside an executable PT_LOAD segment   |
|     - e_entry must reside within initialized file data (p_filesz)       |
+-------------------------------------------------------------------------+
```

---

## 3. W^X Policy Enforcement

Under the Write XOR Execute (W^X) security model, memory pages must never be simultaneously writable and executable. This mitigates arbitrary shellcode injection into writable buffers.

```c
/* W^X Enforcement in elf64_validate() */
if ((phdr->p_flags & PF_W) && (phdr->p_flags & PF_X)) {
    return ELF64_ERR_WX; /* Reject immediately */
}
```

During page-table mapping in `elf64_load()`:
- Text segments (`PF_X | PF_R`) are mapped with `VMM_FLAG_PRESENT | VMM_FLAG_USER` (read-only, executable).
- Data/BSS segments (`PF_W | PF_R`) are mapped with `VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_USER | VMM_FLAG_NO_EXECUTE` (writable, NX).

---

## 4. Stack Placement & Guard Page

- **User Stack**: Allocated at virtual address `0x00007FFFF0000000ULL` (16 KiB = 4 pages), top at `0x00007FFFF000FFF0` (16-byte aligned).
- **Guard Page**: The 4 KiB page directly beneath the stack (`0x00007FFFEFFFF000ULL`) is explicitly unmapped via `vmm64_unmap_page_in()`. Any stack overflow triggers an immediate `#PF` rather than corrupting adjacent memory.

---

## 5. Automated Verification Results

In-kernel Test Fixture Suite (Tests 01, 02, and 03 in `userspace_tests64.c`):
- `[PASS]` Corrupt magic rejected (`ELF64_ERR_MAGIC`)
- `[PASS]` 32-bit ELF rejected (`ELF64_ERR_CLASS`)
- `[PASS]` Big-endian ELF rejected (`ELF64_ERR_CLASS`)
- `[PASS]` ARM/non-x86_64 machine type rejected (`ELF64_ERR_MACHINE`)
- `[PASS]` Oversized program header table rejected (`ELF64_ERR_BOUNDS`)
- `[PASS]` `p_filesz > p_memsz` rejected (`ELF64_ERR_SEGMENT`)
- `[PASS]` Segment exceeding file bounds rejected (`ELF64_ERR_BOUNDS`)
- `[PASS]` Kernel address in user segment rejected (`ELF64_ERR_SEGMENT`)
- `[PASS]` W+X segment rejected (`ELF64_ERR_WX`)
- `[PASS]` `PT_DYNAMIC` segment rejected (`ELF64_ERR_TYPE`)
- `[PASS]` Entry point outside segment rejected (`ELF64_ERR_ENTRY`)

