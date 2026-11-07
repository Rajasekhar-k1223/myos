#ifndef ELSEA_X86_64_PMM64_H
#define ELSEA_X86_64_PMM64_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "shared/boot_info.h"

typedef struct {
    uint64_t total_memory_bytes;
    uint64_t usable_memory_bytes;
    uint64_t reserved_memory_bytes;
    uint64_t reclaimable_memory_bytes;
    uint64_t mmio_memory_bytes;
    uint64_t framebuffer_memory_bytes;
    uint64_t kernel_reserved_bytes;
    uint64_t total_frames;
    uint64_t free_frames;
    uint64_t used_frames;
    uint64_t highest_phys_addr;
} pmm64_stats_t;

void pmm64_init(const elsea_uefi_boot_info_t* bi);
uint64_t pmm64_alloc_frame(void);
uint64_t pmm64_alloc_frames(size_t count);
uint64_t pmm64_alloc_frames_aligned(size_t count, uint64_t alignment, uint64_t max_phys);
void pmm64_free_frame(uint64_t phys_addr);
void pmm64_free_frames(uint64_t phys_addr, size_t count);
void pmm64_get_stats(pmm64_stats_t* out_stats);
void pmm64_print_diagnostics(void);

#endif /* ELSEA_X86_64_PMM64_H */
