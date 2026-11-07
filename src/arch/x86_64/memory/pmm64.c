#include "pmm64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include <string.h>

extern uint8_t _kernel_start[];
extern uint8_t _kernel_end[];

/* EFI Memory Descriptor layout */
typedef struct {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} __attribute__((packed)) efi_desc_t;

/* EFI Memory Type Enums */
#define EFI_MEM_RESERVED            0
#define EFI_MEM_LOADER_CODE         1
#define EFI_MEM_LOADER_DATA         2
#define EFI_MEM_BOOT_SERVICES_CODE  3
#define EFI_MEM_BOOT_SERVICES_DATA  4
#define EFI_MEM_RUNTIME_SERVICES_CODE 5
#define EFI_MEM_RUNTIME_SERVICES_DATA 6
#define EFI_MEM_CONVENTIONAL        7
#define EFI_MEM_UNUSABLE            8
#define EFI_MEM_ACPI_RECLAIM        9
#define EFI_MEM_ACPI_NVS            10
#define EFI_MEM_MMIO                11
#define EFI_MEM_MMIO_PORT           12
#define EFI_MEM_PAL_CODE            13
#define EFI_MEM_PERSISTENT          14

#define PAGE_SIZE 4096ULL

static uint64_t* g_pmm_bitmap = NULL;
static uint64_t  g_pmm_bitmap_size_bytes = 0;
static uint64_t  g_pmm_total_frames = 0;
static uint64_t  g_pmm_free_frames = 0;
static uint64_t  g_pmm_used_frames = 0;
static uint64_t  g_pmm_highest_addr = 0;

static pmm64_stats_t g_stats;

static inline void bitmap_set(uint64_t frame) {
    if (frame >= g_pmm_total_frames) return;
    g_pmm_bitmap[frame / 64] |= (1ULL << (frame % 64));
}

static inline void bitmap_clear(uint64_t frame) {
    if (frame >= g_pmm_total_frames) return;
    g_pmm_bitmap[frame / 64] &= ~(1ULL << (frame % 64));
}

static inline bool bitmap_test(uint64_t frame) {
    if (frame >= g_pmm_total_frames) return true;
    return (g_pmm_bitmap[frame / 64] & (1ULL << (frame % 64))) != 0;
}

static void mark_region_used(uint64_t base, uint64_t size) {
    uint64_t start_frame = base / PAGE_SIZE;
    uint64_t end_frame   = (base + size + PAGE_SIZE - 1) / PAGE_SIZE;

    for (uint64_t f = start_frame; f < end_frame && f < g_pmm_total_frames; f++) {
        if (!bitmap_test(f)) {
            bitmap_set(f);
            if (g_pmm_free_frames > 0) g_pmm_free_frames--;
            g_pmm_used_frames++;
        }
    }
}

static void mark_region_free(uint64_t base, uint64_t size) {
    uint64_t start_frame = (base + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t end_frame   = (base + size) / PAGE_SIZE;

    for (uint64_t f = start_frame; f < end_frame && f < g_pmm_total_frames; f++) {
        if (bitmap_test(f)) {
            bitmap_clear(f);
            g_pmm_free_frames++;
            if (g_pmm_used_frames > 0) g_pmm_used_frames--;
        }
    }
}

void pmm64_init(const elsea_uefi_boot_info_t* bi) {
    memset(&g_stats, 0, sizeof(g_stats));
    if (!bi || !bi->mmap_addr || bi->mmap_size == 0 || bi->mmap_desc_size == 0) {
        serial64_print("[PMM] FATAL: Invalid memory map pointers in boot info!\n");
        return;
    }

    uint8_t* mmap_ptr  = (uint8_t*)bi->mmap_addr;
    uint32_t desc_size = bi->mmap_desc_size;
    uint32_t num_descs = bi->mmap_size / desc_size;

    /* Pass 1: Scan for highest physical memory address and compile statistics */
    g_pmm_highest_addr = 0;
    for (uint32_t i = 0; i < num_descs; i++) {
        efi_desc_t* desc = (efi_desc_t*)(mmap_ptr + i * desc_size);
        uint64_t bytes = desc->number_of_pages * PAGE_SIZE;
        uint64_t end_addr = desc->physical_start + bytes;

        g_stats.total_memory_bytes += bytes;

        if (desc->type == EFI_MEM_CONVENTIONAL) {
            g_stats.usable_memory_bytes += bytes;
            if (end_addr > g_pmm_highest_addr) {
                g_pmm_highest_addr = end_addr;
            }
        } else if (desc->type == EFI_MEM_BOOT_SERVICES_CODE || desc->type == EFI_MEM_BOOT_SERVICES_DATA) {
            g_stats.reclaimable_memory_bytes += bytes;
            if (end_addr > g_pmm_highest_addr) {
                g_pmm_highest_addr = end_addr;
            }
        } else if (desc->type == EFI_MEM_MMIO || desc->type == EFI_MEM_MMIO_PORT) {
            g_stats.mmio_memory_bytes += bytes;
        } else {
            g_stats.reserved_memory_bytes += bytes;
        }
    }

    /* Cap tracked memory to highest conventional RAM or reasonable 64-bit bounds (e.g. 16 GiB) */
    if (g_pmm_highest_addr == 0) {
        g_pmm_highest_addr = 2ULL * 1024ULL * 1024ULL * 1024ULL; /* 2 GiB fallback */
    }

    g_pmm_total_frames = g_pmm_highest_addr / PAGE_SIZE;
    g_pmm_bitmap_size_bytes = (g_pmm_total_frames + 7) / 8;
    g_pmm_bitmap_size_bytes = (g_pmm_bitmap_size_bytes + 7) & ~7ULL; /* Align to 8 bytes */

    /* Locate a conventional memory block large enough to hold the bitmap (placed above kernel) */
    uint64_t bitmap_phys = 0;
    uint64_t kernel_end_phys = (uint64_t)_kernel_end;

    for (uint32_t i = 0; i < num_descs; i++) {
        efi_desc_t* desc = (efi_desc_t*)(mmap_ptr + i * desc_size);
        if (desc->type == EFI_MEM_CONVENTIONAL) {
            uint64_t desc_end = desc->physical_start + desc->number_of_pages * PAGE_SIZE;
            uint64_t candidate = desc->physical_start;
            if (candidate < kernel_end_phys) {
                candidate = (kernel_end_phys + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
            }
            if (candidate + g_pmm_bitmap_size_bytes <= desc_end) {
                bitmap_phys = candidate;
                break;
            }
        }
    }

    if (!bitmap_phys) {
        serial64_print("[PMM] FATAL: Unable to allocate physical memory for frame bitmap!\n");
        return;
    }

    g_pmm_bitmap = (uint64_t*)bitmap_phys;
    /* Initially mark all frames as reserved (set all bits to 1) */
    memset(g_pmm_bitmap, 0xFF, g_pmm_bitmap_size_bytes);
    g_pmm_used_frames = g_pmm_total_frames;
    g_pmm_free_frames = 0;

    /* Pass 2: Mark conventional memory and reclaimed boot-services memory as free (bits = 0) */
    for (uint32_t i = 0; i < num_descs; i++) {
        efi_desc_t* desc = (efi_desc_t*)(mmap_ptr + i * desc_size);
        if (desc->type == EFI_MEM_CONVENTIONAL ||
            desc->type == EFI_MEM_BOOT_SERVICES_CODE ||
            desc->type == EFI_MEM_BOOT_SERVICES_DATA) {
            mark_region_free(desc->physical_start, desc->number_of_pages * PAGE_SIZE);
        }
    }

    /* Pass 3: Protect critical reservations */
    /* 1. Low 1 MiB (Real Mode, IVT, BDA, EBDA, Legacy ROMs) */
    mark_region_used(0x00000000, 0x00100000);

    /* 2. Kernel code, rodata, data, and bss */
    uint64_t kernel_start_phys = (uint64_t)_kernel_start;
    mark_region_used(kernel_start_phys, kernel_end_phys - kernel_start_phys);
    g_stats.kernel_reserved_bytes = kernel_end_phys - kernel_start_phys;

    /* 3. PMM Bitmap itself */
    mark_region_used(bitmap_phys, g_pmm_bitmap_size_bytes);

    /* 4. Boot Info Structure */
    mark_region_used((uint64_t)bi, sizeof(*bi));

    /* 5. Memory Map Descriptor Array */
    mark_region_used(bi->mmap_addr, bi->mmap_size);

    /* 6. GOP Framebuffer */
    if (bi->fb_base && bi->fb_size) {
        mark_region_used(bi->fb_base, bi->fb_size);
        g_stats.framebuffer_memory_bytes = bi->fb_size;
    }

    /* 7. Initrd if loaded */
    if (bi->initrd_phys_base && bi->initrd_size_bytes) {
        mark_region_used(bi->initrd_phys_base, bi->initrd_size_bytes);
    }

    g_stats.total_frames = g_pmm_total_frames;
    g_stats.free_frames  = g_pmm_free_frames;
    g_stats.used_frames  = g_pmm_used_frames;
    g_stats.highest_phys_addr = g_pmm_highest_addr;

    serial64_printf("[PMM] Initialized frame allocator: %d free frames (%d MiB), %d reserved frames\n",
                    g_pmm_free_frames, (g_pmm_free_frames * PAGE_SIZE) / (1024 * 1024), g_pmm_used_frames);
}

uint64_t pmm64_alloc_frame(void) {
    uint64_t num_words = g_pmm_total_frames / 64;
    for (uint64_t w = 0; w < num_words; w++) {
        if (g_pmm_bitmap[w] != 0xFFFFFFFFFFFFFFFFULL) {
            /* Found word with at least one free bit (0) */
            for (int b = 0; b < 64; b++) {
                uint64_t frame = w * 64 + b;
                if (!bitmap_test(frame)) {
                    bitmap_set(frame);
                    if (g_pmm_free_frames > 0) g_pmm_free_frames--;
                    g_pmm_used_frames++;
                    return frame * PAGE_SIZE;
                }
            }
        }
    }
    return 0; /* Out of memory */
}

uint64_t pmm64_alloc_frames(size_t count) {
    if (count == 0) return 0;
    if (count == 1) return pmm64_alloc_frame();

    uint64_t consecutive = 0;
    uint64_t start_frame = 0;

    for (uint64_t f = 0; f < g_pmm_total_frames; f++) {
        if (!bitmap_test(f)) {
            if (consecutive == 0) start_frame = f;
            consecutive++;
            if (consecutive == count) {
                for (uint64_t i = 0; i < count; i++) {
                    bitmap_set(start_frame + i);
                }
                g_pmm_free_frames -= count;
                g_pmm_used_frames += count;
                return start_frame * PAGE_SIZE;
            }
        } else {
            consecutive = 0;
        }
    }
    return 0;
}

uint64_t pmm64_alloc_frames_aligned(size_t count, uint64_t alignment, uint64_t max_phys) {
    if (count == 0) return 0;
    if (alignment < PAGE_SIZE) alignment = PAGE_SIZE;
    uint64_t align_frames = alignment / PAGE_SIZE;
    if (align_frames == 0) align_frames = 1;

    uint64_t max_frame = g_pmm_total_frames;
    if (max_phys != 0 && (max_phys / PAGE_SIZE) < max_frame) {
        max_frame = (max_phys / PAGE_SIZE) + 1;
    }

    for (uint64_t f = 0; f + count <= max_frame; f += align_frames) {
        bool all_free = true;
        for (uint64_t i = 0; i < count; i++) {
            if (bitmap_test(f + i)) {
                all_free = false;
                break;
            }
        }
        if (all_free) {
            for (uint64_t i = 0; i < count; i++) {
                bitmap_set(f + i);
            }
            g_pmm_free_frames -= count;
            g_pmm_used_frames += count;
            return f * PAGE_SIZE;
        }
    }
    return 0;
}

void pmm64_free_frame(uint64_t phys_addr) {
    uint64_t frame = phys_addr / PAGE_SIZE;
    if (frame < g_pmm_total_frames && bitmap_test(frame)) {
        bitmap_clear(frame);
        g_pmm_free_frames++;
        if (g_pmm_used_frames > 0) g_pmm_used_frames--;
    }
}

void pmm64_free_frames(uint64_t phys_addr, size_t count) {
    for (size_t i = 0; i < count; i++) {
        pmm64_free_frame(phys_addr + i * PAGE_SIZE);
    }
}

void pmm64_get_stats(pmm64_stats_t* out_stats) {
    if (!out_stats) return;
    g_stats.free_frames = g_pmm_free_frames;
    g_stats.used_frames = g_pmm_used_frames;
    *out_stats = g_stats;
}

void pmm64_print_diagnostics(void) {
    serial64_print("\n=======================================================\n");
    serial64_print("      ELSEA OS Physical Memory Manager (PMM64)         \n");
    serial64_print("=======================================================\n");
    serial64_printf("  Total System RAM:     %d MiB\n", g_stats.total_memory_bytes / (1024 * 1024));
    serial64_printf("  Conventional RAM:     %d MiB\n", g_stats.usable_memory_bytes / (1024 * 1024));
    serial64_printf("  Reclaimable Boot RAM: %d MiB\n", g_stats.reclaimable_memory_bytes / (1024 * 1024));
    serial64_printf("  Reserved Firmware RAM:%d MiB\n", g_stats.reserved_memory_bytes / (1024 * 1024));
    serial64_printf("  PCI MMIO Address Space:%d MiB\n", g_stats.mmio_memory_bytes / (1024 * 1024));
    serial64_printf("  GOP Framebuffer Res:  %d KiB\n", g_stats.framebuffer_memory_bytes / 1024);
    serial64_printf("  Kernel Image Res:     %d KiB\n", g_stats.kernel_reserved_bytes / 1024);
    serial64_printf("  Total Tracked Frames: %d (Highest: 0x%x)\n", g_pmm_total_frames, g_pmm_highest_addr);
    serial64_printf("  Free Frames Available:%d (%d MiB)\n", g_pmm_free_frames, (g_pmm_free_frames * PAGE_SIZE) / (1024 * 1024));
    serial64_printf("  Reserved Frames:      %d (%d MiB)\n", g_pmm_used_frames, (g_pmm_used_frames * PAGE_SIZE) / (1024 * 1024));
    serial64_print("=======================================================\n");

    fbconsole64_printf("PMM64: %d MiB Free / %d MiB Total | Highest Phys: 0x%x\n",
                       (g_pmm_free_frames * PAGE_SIZE) / (1024 * 1024),
                       (g_pmm_total_frames * PAGE_SIZE) / (1024 * 1024),
                       g_pmm_highest_addr);
}

