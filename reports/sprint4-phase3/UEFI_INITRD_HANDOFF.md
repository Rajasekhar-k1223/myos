# ELSEA OS – Sprint 4 Phase 3 Report
# UEFI Initrd Memory Handoff Protocol & ABI v3

## 1. Objective

This report details the protocol and handoff mechanism by which the UEFI bootloader (`BOOTX64.EFI`) loads, verifies, and delivers the initial RAM disk (`initrd.tar`) to the native 64-bit kernel (`kernel64.bin`).

## 2. Boot Information ABI v3 (`src/shared/boot_info.h`)

The handoff structure was extended from ABI v2 to ABI v3:
- Added `initrd_format`: Format code (`INITRD_FORMAT_USTAR = 1`).
- Added `initrd_checksum`: Adler32 / rolling checksum of initrd bytes calculated by the loader.
- Added `storage_boot_lba`: Starting LBA of root partition.
- Added `storage_drive_index`: Firmware drive index.

```c
#define ELSEA_BOOT_INFO_VERSION 3
#define INITRD_FORMAT_NONE   0
#define INITRD_FORMAT_USTAR  1

typedef struct elsea_uefi_boot_info {
    uint32_t magic;              /* 0x454C5345 'ELSE' */
    uint32_t version;            /* 3 */
    uint64_t flags;

    /* Framebuffer GOP info */
    uint64_t fb_base;
    uint64_t fb_size;
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;
    uint32_t fb_format;

    /* Kernel and Initrd memory */
    uint64_t kernel_phys_base;
    uint64_t kernel_size_bytes;
    uint64_t initrd_phys_base;
    uint64_t initrd_size_bytes;
    uint32_t initrd_format;
    uint32_t initrd_checksum;

    /* Memory map info */
    uint64_t mmap_addr;
    uint64_t mmap_size;
    uint64_t mmap_desc_size;
    uint32_t mmap_desc_version;

    /* Storage discovery hint */
    uint64_t storage_boot_lba;
    uint32_t storage_drive_index;
    uint32_t reserved;
} __attribute__((packed)) elsea_uefi_boot_info_t;
```

## 3. Loader Deployment Sequence (`src/uefi/main.c`)

1. **Pre-Allocation:**
   `BOOTX64.EFI` requests physical page allocation at `0x04000000` (64 MiB boundary) via `AllocatePages` using `EfiLoaderData`. If that address is contested, `AllocateAnyPages` is used.
2. **Payload Loading:**
   The loader checks the EFI System Partition (`/EFI/ELSEA/INITRD.TAR` or `/EFI/BOOT/INITRD.TAR`). If present, it loads the file directly into memory; otherwise, it copies the linked payload (`g_embedded_initrd64_start`).
3. **Integrity Checksum:**
   An Adler32 checksum is calculated across the buffer and populated into `boot_info->initrd_checksum`.
4. **Memory Map Reservation:**
   During `ExitBootServices`, the initrd buffer is tagged as `EfiLoaderData`.
5. **Kernel PMM64 Ingestion:**
   Upon kernel initialization (`pmm64.c`), `pmm64_init` marks all physical frames from `initrd_phys_base` to `initrd_phys_base + initrd_size_bytes` as reserved, ensuring the kernel heap or frame allocator never overwrites the ramdisk.

## 4. Verification

- Serial output confirms:
  ```
  [UEFI-LOADER] Deployed embedded initrd64.tar (51200 bytes) to physical address 0x04000000
  [UEFI-LOADER] Initrd registered in boot_info (Checksum: 0xF55F44A6)
  ...
  [INITRD64] Validating initrd payload at 0x04000000 (51200 bytes)...
  [INITRD64] Checksum verified: 0xF55F44A6
  [TAR64] Valid USTAR archive confirmed at 0x04000000 (51200 bytes)
  ```

