#ifndef ELSEA_SHARED_BOOT_INFO_H
#define ELSEA_SHARED_BOOT_INFO_H

#include <stdint.h>
#include <stddef.h>

#define ELSEA_BOOT_INFO_MAGIC      0x454C5345 /* "ELSE" */
#define ELSEA_BOOT_INFO_VERSION    3          /* Sprint 4 Phase 3: Filesystem & Initrd ABI v3 */

/* Boot capability & verification flags */
#define ELSEA_BOOT_FLAG_GOP_ACTIVE     (1 << 0)
#define ELSEA_BOOT_FLAG_MMAP_VALID     (1 << 1)
#define ELSEA_BOOT_FLAG_EBS_SUCCESS    (1 << 2)
#define ELSEA_BOOT_FLAG_KERNEL_LOADED  (1 << 3)
#define ELSEA_BOOT_FLAG_ACPI_FOUND     (1 << 4)
#define ELSEA_BOOT_FLAG_LONG_MODE      (1 << 5)
#define ELSEA_BOOT_FLAG_INITRD_LOADED  (1 << 6)
#define ELSEA_BOOT_FLAG_STORAGE_PROBED (1 << 7)

#define ELSEA_INITRD_FORMAT_NONE 0
#define ELSEA_INITRD_FORMAT_TAR  1

/* Pixel formats matching EFI_GRAPHICS_PIXEL_FORMAT */
#define ELSEA_FB_FORMAT_RGB8  0 /* Red, Green, Blue, Reserved */
#define ELSEA_FB_FORMAT_BGR8  1 /* Blue, Green, Red, Reserved */
#define ELSEA_FB_FORMAT_BITMASK 2
#define ELSEA_FB_FORMAT_BLTONLY 3

/**
 * Standardized UEFI Boot Information Structure.
 * Passed by BOOTX64.EFI to the native x86-64 kernel via register RDI.
 * All memory referenced by this structure is owned by the kernel after ExitBootServices.
 */
typedef struct {
    uint32_t magic;                 /* 0x454C5345 */
    uint32_t version;               /* 2 */
    uint32_t struct_size;           /* sizeof(elsea_uefi_boot_info_t) */
    uint32_t bootloader_version;    /* e.g. 0x00040002 (v4.2) */

    uint64_t flags;                 /* ELSEA_BOOT_FLAG_* */

    /* Framebuffer information (GOP) */
    uint64_t fb_base;               /* Physical address of GOP linear framebuffer */
    uint64_t fb_size;               /* Framebuffer size in bytes */
    uint32_t fb_width;              /* Horizontal pixels */
    uint32_t fb_height;             /* Vertical pixels */
    uint32_t fb_pitch;              /* Scanline stride in bytes */
    uint32_t fb_format;             /* ELSEA_FB_FORMAT_* */

    /* Memory map information */
    uint64_t mmap_addr;             /* Physical address of EFI_MEMORY_DESCRIPTOR array */
    uint64_t mmap_size;             /* Total byte size of memory map */
    uint32_t mmap_desc_size;        /* Size of each descriptor (typically 48) */
    uint32_t mmap_desc_version;     /* Descriptor format version (typically 1) */
    uint64_t total_conventional_ram;/* Usable RAM below 4G + above 4G */
    uint64_t total_system_ram;      /* Total reported RAM */

    /* Kernel payload layout */
    uint64_t kernel_phys_base;      /* Physical load address of 64-bit kernel */
    uint64_t kernel_virt_base;      /* Virtual base address of 64-bit kernel */
    uint64_t kernel_size_bytes;     /* Loaded kernel image byte size */
    uint64_t kernel_entry_point;    /* Entry point (_start64) */

    /* Initrd payload layout */
    uint64_t initrd_phys_base;      /* Physical address of initrd archive */
    uint64_t initrd_size_bytes;     /* Size of initrd in bytes */
    uint32_t initrd_format;         /* ELSEA_INITRD_FORMAT_* */
    uint32_t initrd_checksum;       /* Checksum / CRC32 of initrd data */

    /* Persistent Storage Boot Information */
    uint64_t storage_boot_lba;      /* LBA of persistent root partition if probed */
    uint32_t storage_drive_index;   /* Drive index (e.g. 0 for primary ATA) */
    uint32_t reserved_phase3;       /* Padding */

    /* Firmware configuration tables */
    uint64_t acpi_rsdp;             /* ACPI RSDP physical address if found */
    uint64_t uefi_system_table;     /* EFI_SYSTEM_TABLE (historical; dead after EBS) */

    /* Diagnostics & Telemetry */
    uint64_t loader_timestamp;      /* TSC or timer ticks at handoff */
    uint32_t com1_baud_rate;        /* Serial port baud rate configured */
    uint32_t reserved_alignment;    /* 64-bit struct padding */
} __attribute__((packed)) elsea_uefi_boot_info_t;

#endif /* ELSEA_SHARED_BOOT_INFO_H */

