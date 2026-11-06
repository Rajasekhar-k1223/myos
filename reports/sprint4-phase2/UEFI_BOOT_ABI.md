# ELSEA OS – UEFI Boot Information ABI Specification
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Kernel Interface Specification**
**File Reference: `src/shared/boot_info.h`**
**Status: Certified / Implemented**

---

## 1. Specification Overview

The transition from UEFI Boot Services to the native 64-bit kernel requires a contract that conveys machine topology, linear framebuffer geometry, memory map descriptors, firmware ACPI roots, and load offsets.

The contract is specified in `src/shared/boot_info.h` as `elsea_uefi_boot_info_t` (ABI Version 2). It replaces temporary ad-hoc structures with a 64-bit aligned, forward-compatible binary interface.

---

## 2. Binary Structure Layout (`elsea_uefi_boot_info_t`)

```c
typedef struct elsea_uefi_boot_info {
    /* 1. Header & Identity */
    uint32_t magic;                    /* Offset 0x00: 0x454C5345 ('ELSE') */
    uint32_t version;                  /* Offset 0x04: ABI Version (2) */
    uint32_t struct_size;              /* Offset 0x08: sizeof(elsea_uefi_boot_info_t) = 192 bytes */
    uint32_t flags;                    /* Offset 0x0C: Feature flags (ELSEA_BOOT_FLAG_*) */

    /* 2. Bootloader Identity */
    char     bootloader_name[32];      /* Offset 0x10: "ELSEA UEFI BOOTX64" */
    uint32_t bootloader_version_major; /* Offset 0x30: Major version (4) */
    uint32_t bootloader_version_minor; /* Offset 0x34: Minor version (2) */

    /* 3. GOP Framebuffer Configuration */
    uint64_t fb_base;                  /* Offset 0x38: Physical base address (e.g. 0x80000000) */
    uint64_t fb_size;                  /* Offset 0x40: Total framebuffer size in bytes */
    uint32_t fb_width;                 /* Offset 0x48: Horizontal resolution (pixels) */
    uint32_t fb_height;                /* Offset 0x4C: Vertical resolution (pixels) */
    uint32_t fb_pitch;                 /* Offset 0x50: Bytes per scanline (stride) */
    uint32_t fb_format;                /* Offset 0x54: PixelFormat (1 = BGRX, 0 = RGBX) */

    /* 4. UEFI Memory Map Metadata */
    uint64_t mmap_addr;                /* Offset 0x58: Physical address of descriptor array */
    uint64_t mmap_size;                /* Offset 0x60: Total size of memory map in bytes */
    uint32_t mmap_desc_size;           /* Offset 0x68: Size of each EFI_MEMORY_DESCRIPTOR */
    uint32_t mmap_desc_version;        /* Offset 0x6C: Descriptor version (1) */
    uint64_t total_conventional_ram;   /* Offset 0x70: Available RAM (EfiConventionalMemory) */
    uint64_t total_system_ram;         /* Offset 0x78: All physical memory reported by UEFI */

    /* 5. ACPI & System Configuration */
    uint64_t acpi_rsdp_addr;           /* Offset 0x80: Physical address of ACPI 1.0/2.0 RSDP */
    uint64_t uefi_system_table;        /* Offset 0x88: Physical address of EFI_SYSTEM_TABLE */

    /* 6. Hardware & Serial Diagnostics */
    uint32_t com1_baud_rate;           /* Offset 0x90: Initialized COM1 baud rate (115200) */
    uint32_t reserved0;                /* Offset 0x94: Alignment padding */

    /* 7. Kernel Memory Layout */
    uint64_t kernel_phys_base;         /* Offset 0x98: Kernel physical load address (0x01000000) */
    uint64_t kernel_virt_base;         /* Offset 0xA0: Kernel virtual base address */
    uint64_t kernel_size_bytes;        /* Offset 0xA8: Kernel executable size */
    uint64_t kernel_entry_point;       /* Offset 0xB0: Initial entry RIP (0x01000000) */

    /* 8. Reserved for Future Expansion */
    uint64_t reserved[2];              /* Offset 0xB8: 16 bytes reserved for Sprint 4 Phase 3 */
} __attribute__((packed, aligned(8))) elsea_uefi_boot_info_t;
```

---

## 3. ABI Feature Flags (`flags`)

The `flags` bitfield conveys which subsystems were negotiated and verified before exiting boot services:

| Flag Name | Value | Description | Verified in Phase 2 |
|---|---|---|:---:|
| `ELSEA_BOOT_FLAG_GOP_VALID` | `0x00000001` | Linear GOP framebuffer is discovered and active. | **YES** |
| `ELSEA_BOOT_FLAG_MMAP_VALID` | `0x00000002` | UEFI memory map descriptors retrieved successfully. | **YES** |
| `ELSEA_BOOT_FLAG_ACPI_VALID` | `0x00000004` | ACPI RSDP table found in EFI System Table. | **YES** |
| `ELSEA_BOOT_FLAG_EBS_SUCCESS` | `0x00000008` | `ExitBootServices` succeeded without errors. | **YES** |
| `ELSEA_BOOT_FLAG_KERNEL_LOADED` | `0x00000020` | Kernel binary loaded into physical RAM at 16 MiB. | **YES** |

During the certified boot run, the kernel confirmed `flags = 0x0000002F`, proving all prerequisite subsystems were active.

---

## 4. Kernel Validation & Security Rules

When `_start64` passes `boot_info` to `kmain64`:
1. **Magic Verification:** `boot_info->magic == 0x454C5345` (`'ELSE'`). Any mismatch immediately halts the machine.
2. **Version Verification:** `boot_info->version == 2`. Older versions are rejected.
3. **Memory Ownership:** Prior to `ExitBootServices`, the memory map buffer belongs to UEFI Boot Services. Once `ExitBootServices` returns, the kernel assumes exclusive ownership of the descriptor buffer at `boot_info->mmap_addr`.
4. **Framebuffer Direct Access:** The physical address `boot_info->fb_base` (`0x80000000`) is confirmed accessible via identity mapping and later remapped in native page tables.

