#ifndef ELSEA_X86_64_VMM64_H
#define ELSEA_X86_64_VMM64_H

#include <stdint.h>
#include <stdbool.h>
#include "shared/boot_info.h"

/* Page entry flags */
#define VMM_FLAG_PRESENT      (1ULL << 0)
#define VMM_FLAG_WRITABLE     (1ULL << 1)
#define VMM_FLAG_USER         (1ULL << 2)
#define VMM_FLAG_WRITE_THROUGH (1ULL << 3)
#define VMM_FLAG_NO_CACHE     (1ULL << 4)
#define VMM_FLAG_ACCESSED     (1ULL << 5)
#define VMM_FLAG_DIRTY        (1ULL << 6)
#define VMM_FLAG_HUGE         (1ULL << 7)  /* 2 MiB in PD, 1 GiB in PDPT */
#define VMM_FLAG_GLOBAL       (1ULL << 8)
#define VMM_FLAG_NO_EXECUTE   (1ULL << 63)

/* Dynamic MMIO Mapping Flags & Definitions */
#define VMM_MMIO_VIRT_BASE     0xFFFFFF8000000000ULL
#define VMM_MMIO_VIRT_END      0xFFFFFF8100000000ULL /* 4 GiB dynamic MMIO window */

#define VMM_MMIO_FLAG_UNCACHEABLE   (1 << 0)
#define VMM_MMIO_FLAG_WRITE_THROUGH (1 << 1)
#define VMM_MMIO_FLAG_READ_ONLY     (1 << 2)

typedef struct {
    uint32_t mappings_created;
    uint32_t mappings_rejected;
    uint32_t mappings_above_4g;
    uint32_t active_mappings;
} vmm64_mmio_stats_t;

void vmm64_init(const elsea_uefi_boot_info_t* bi);
bool vmm64_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
bool vmm64_map_page_in(uint64_t* pml4, uint64_t virt, uint64_t phys, uint64_t flags);
void vmm64_unmap_page(uint64_t virt);
void vmm64_unmap_page_in(uint64_t* pml4, uint64_t virt);
uint64_t vmm64_get_pml4(void);
uint64_t* vmm64_create_pml4(void);
void vmm64_destroy_pml4(uint64_t* pml4);
void vmm64_switch_pml4(uint64_t pml4_phys);
bool vmm64_check_user_access(uint64_t* pml4, uint64_t vaddr, size_t len, bool write_access);
int copy_from_user64(void* dst, const void* user_src, size_t len);
int copy_to_user64(void* user_dst, const void* src, size_t len);
int copy_user_string64(char* dst, const char* user_src, size_t max_len);
void vmm64_test_page_fault(void);

int vmm64_map_mmio(
    uint64_t physical_address,
    uint64_t size,
    uint32_t flags,
    uint64_t *virtual_address
);

int vmm64_unmap_mmio(
    uint64_t virtual_address,
    uint64_t size
);

void vmm64_get_mmio_stats(vmm64_mmio_stats_t *out_stats);
void vmm64_test_mmio(void);

#endif /* ELSEA_X86_64_VMM64_H */
