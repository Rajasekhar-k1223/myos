# ELSEA OS – Sprint 4 Phase 4 Report 01
# Native x86-64 ELF Binary Loader Architecture & Verification

## 1. Executive Summary
ELSEA OS has established a native x86-64 Executable and Linkable Format (ELF64) loader subsystem (`src/arch/x86_64/kernel/elf64.c`, `elf64.h`) supporting static Ring 3 userspace binaries. The loader validates headers, machine architectures, program header tables, memory bounds, loads `PT_LOAD` segments, zeroes BSS regions, and maps isolated user-space memory pages into process-specific 4-level PML4 page tables.

## 2. ELF64 Specification & Validation Mechanics

### 2.1 Header Verification Protocol
The loader enforces strict validation before allocating memory or mapping pages:
- **ELF Magic Number**: Must match `0x7F 'E' 'L' 'F'` (`0x464C457F`).
- **Target Class**: Must equal `ELFCLASS64` (`2`). 32-bit ELF binaries are safely rejected with error code `ELF64_ERR_CLASS`.
- **Data Encoding**: Little-Endian (`ELFDATA2LSB` = `1`).
- **Machine Architecture**: `EM_X86_64` (`62` / `0x3E`). Non-x86-64 binaries are rejected with `ELF64_ERR_MACHINE`.
- **Object Type**: `ET_EXEC` (`2`) or `ET_DYN` (`3`).
- **Header Sizes**: Minimum 64-byte `Elf64_Ehdr`, valid program header count (`e_phnum > 0`), valid entry offset (`e_entry != 0`).

```c
int elf64_validate(const void* buf, size_t size) {
    if (!buf || size < sizeof(Elf64_Ehdr)) return ELF64_ERR_TRUNC;
    const Elf64_Ehdr* ehdr = (const Elf64_Ehdr*)buf;
    if (*(const uint32_t*)ehdr->e_ident != ELF_MAGIC) return ELF64_ERR_MAGIC;
    if (ehdr->e_ident[4] != ELFCLASS64) return ELF64_ERR_CLASS;
    if (ehdr->e_machine != EM_X86_64) return ELF64_ERR_MACHINE;
    ...
}
```

### 2.2 Segment Loading & Memory Protection
Program headers (`Elf64_Phdr`) are traversed:
- Only `PT_LOAD` segments are mapped into the virtual address space.
- Canonical user virtual address limits are enforced (`0x0000000000400000` to `0x00007FFFFFFFFFFF`).
- Any attempt to map code or data into higher-half kernel space (`0xFFFF800000000000ULL`) is rejected with `ELF64_ERR_BOUNDS`.
- Hardware protection flags are applied:
  - `PF_R`: `VMM_FLAG_PRESENT | VMM_FLAG_USER`
  - `PF_W`: `VMM_FLAG_WRITABLE`
  - `!PF_X`: `VMM_FLAG_NO_EXECUTE` (NX bit enforced via EFER)
- BSS zeroing: Whenever `p_memsz > p_filesz`, the residual bytes within the page frames are zero-initialized.

### 2.3 User Stack Configuration
A dedicated 64 KiB user stack is allocated starting at virtual address `0x00007FFFF0000000` through `0x00007FFFF0010000`. The initial stack pointer is 16-byte aligned at `0x00007FFFF000FFF0` in strict accordance with the System V AMD64 ABI.

## 3. Test Results & Verification
- **Test A (ELF64 Validation)**: PASSED. Rejected invalid magic, rejected ELFCLASS32, accepted authentic 64-bit binaries.
- **Test B (Static ELF64 Loading & Mapping)**: PASSED. Successfully loaded `/sbin/init.elf` and `/bin/sh64.elf`, mapped entry points at `0x400000`, allocated user stack.

