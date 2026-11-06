#ifndef ELSEA_UEFI_BOOT_INFO_H
#define ELSEA_UEFI_BOOT_INFO_H

#include <stdint.h>

#define ELSEA_BOOT_INFO_MAGIC   0x454C5345 /* "ELSE" */
#define ELSEA_BOOT_INFO_VERSION 1

#define ELSEA_BOOT_FLAG_GOP_ACTIVE   (1 << 0)
#define ELSEA_BOOT_FLAG_MMAP_VALID   (1 << 1)
#define ELSEA_BOOT_FLAG_EBS_SUCCESS  (1 << 2)

typedef struct {
    uint32_t magic;                 /* 0x454C5345 */
    uint32_t version;               /* 1 */
    uint32_t flags;                 /* ELSEA_BOOT_FLAG_* */
    uint32_t reserved;

    /* Framebuffer information (GOP) */
    uint64_t fb_base;               /* Linear physical address of VRAM */
    uint32_t fb_size;               /* Size in bytes */
    uint32_t fb_width;              /* Width in pixels */
    uint32_t fb_height;             /* Height in pixels */
    uint32_t fb_pitch;              /* Scanline pitch in bytes */
    uint32_t fb_format;             /* Pixel format: 0=RGB, 1=BGR, etc. */

    /* Memory map information */
    uint64_t mmap_addr;             /* Physical address of EFI_MEMORY_DESCRIPTOR array */
    uint32_t mmap_size;             /* Total size of memory map in bytes */
    uint32_t mmap_desc_size;        /* Size of each descriptor */
    uint32_t mmap_desc_version;     /* Descriptor version */
    uint64_t total_conventional_ram;/* Usable RAM in bytes */
    uint64_t total_system_ram;      /* Total reported RAM in bytes */

    /* Firmware references */
    uint64_t uefi_system_table;     /* EFI_SYSTEM_TABLE pointer */
    uint64_t acpi_rsdp;             /* ACPI RSDP pointer if found */

    /* Kernel execution tracking */
    uint64_t loader_entry_time;     /* Timestamp or counter */
    uint64_t kernel_entry_point;    /* Destination kernel entry */
} elsea_uefi_boot_info_t;

#endif /* ELSEA_UEFI_BOOT_INFO_H */
