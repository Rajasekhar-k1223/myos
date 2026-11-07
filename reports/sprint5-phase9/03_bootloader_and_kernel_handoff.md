# ELSEA OS – Sprint 5 Phase 9: Report 03
# Bootloader & Kernel Handoff: Memory Descriptors & ABI v3

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Bootloader Artifact:** `src/uefi/BOOTX64.EFI`  
**Kernel Payload Artifact:** `kernel64.bin`  
**RAM Disk Artifact:** `initrd64.tar`  

---

## 1. Overview

This report details the architectural handoff protocol between `BOOTX64.EFI` and the native x86-64 kernel payload `kernel64.bin`. The bootloader prepares memory regions, copies kernel and initrd payloads, builds the ABI v3 `boot_info_t` structure, passes the ACPI RSDP physical pointer, and jumps to long-mode kernel entry.

---

## 2. Bootloader Payload Deployment

### 2.1 Fixed Physical Placement
To ensure predictable physical addressing before full virtual memory paging is initialized, `BOOTX64.EFI` allocates memory at predetermined physical addresses:
1. **Kernel Image Base:** `0x01000000` (16 MiB physical boundary)
   - Size allocated: Up to 16 MiB (`AllocateAddress` with `EfiLoaderData`).
   - If `AllocateAddress` returns `EFI_NOT_FOUND` or memory occupied, loader dynamically requests pages below 4 GiB and updates kernel entry point.
2. **Initial RAM Disk Base:** `0x04000000` (64 MiB physical boundary)
   - Size: `1034240 bytes` (1010 KiB).
   - Contains essential userspace utilities, dynamic libraries, fonts, and recovery tools.
3. **Boot Information Structure:** Allocated at physical address passed via `%rdi`.

### 2.2 Boot Info Structure (ABI Version 3)
The kernel expects the ABI v3 boot structure defined in `src/shared/boot_info.h`:
```c
typedef struct boot_info {
    uint32_t magic;            // 0x454C5345 ("ELSE")
    uint32_t version;          // ABI Version 3
    uint64_t flags;            // Capabilities and valid fields
    uint64_t fb_addr;          // Linear physical address of GOP framebuffer
    uint32_t fb_width;         // Display width in pixels
    uint32_t fb_height;        // Display height in pixels
    uint32_t fb_pitch;         // Bytes per scanline
    uint32_t fb_bpp;           // Bits per pixel (32)
    uint64_t rsdp_addr;        // ACPI 2.0+ 64-bit RSDP physical address
    uint64_t initrd_addr;      // Physical base address of initrd.tar
    uint64_t initrd_size;      // Size in bytes of initrd.tar
    uint64_t mmap_addr;        // Physical address of EFI memory descriptor array
    uint32_t mmap_size;        // Size of descriptor array in bytes
    uint32_t mmap_desc_size;   // Size of each descriptor in bytes
    uint32_t mmap_desc_ver;    // EFI descriptor format version
} boot_info_t;
```

---

## 3. Register State at Kernel Entry

At the moment `BOOTX64.EFI` transfers execution to `0x01000000`:
- **CPU Mode:** 64-bit Long Mode (`IA32_EFER.LME = 1`, `IA32_EFER.LMA = 1`, `CR0.PG = 1`, `CR4.PAE = 1`).
- **Interrupts:** Disabled (`CLI`, `RFLAGS.IF = 0`).
- **%rdi:** Pointer to `boot_info_t` structure.
- **%rsi / %rdx / %rcx:** Zeroed.
- **Segment Registers:** CS = 64-bit Code Segment, DS/ES/SS/FS/GS = 64-bit Data Segment descriptors.
- **Stack Pointer (%rsp):** Valid 16-byte aligned bootloader stack.

---

## 4. Kernel Bootstrap & Validation

Upon entering `kmain64`:
1. **Magic Verification:** Asserts `boot_info->magic == 0x454C5345` (`ELSE`).
2. **ABI Check:** Asserts `boot_info->version == 3`.
3. **ACPI Discovery:** Reads `boot_info->rsdp_addr` and validates RSDP revision (ACPI 2.0+ XSDT).
4. **Physical Memory Management:** Iterates through `mmap_addr` descriptors to populate `pmm64` free frame bitmap.
5. **Virtual Memory Setup:** Builds 4-level paging hierarchy mapping kernel identity space, MMIO region, and userspace.

---

## 5. Verification Results

| Parameter | Observed Value | Expected Contract | Result |
| :--- | :--- | :--- | :--- |
| Magic Value | `0x454C5345` | `0x454C5345` ("ELSE") | **PASS** |
| ABI Version | `3` | `3` | **PASS** |
| Kernel Base Physical | `0x01000000` | 16 MiB boundary | **PASS** |
| Initrd Base Physical | `0x04000000` | 64 MiB boundary | **PASS** |
| Initrd Checksum | `0xE785AC6C` | Valid TAR Header | **PASS** |
| ACPI RSDP Pointer | `0x7F77E014` | Valid ACPI 2.0+ Table | **PASS** |
| Memory Descriptors | 127 entries parsed | $>0$ Usable RAM frames | **PASS** |
