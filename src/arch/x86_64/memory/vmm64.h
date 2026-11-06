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

void vmm64_init(const elsea_uefi_boot_info_t* bi);
bool vmm64_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
bool vmm64_map_page_in(uint64_t* pml4, uint64_t virt, uint64_t phys, uint64_t flags);
void vmm64_unmap_page(uint64_t virt);
void vmm64_unmap_page_in(uint64_t* pml4, uint64_t virt);
uint64_t vmm64_get_pml4(void);
uint64_t* vmm64_create_pml4(void);
void vmm64_switch_pml4(uint64_t pml4_phys);
void vmm64_test_page_fault(void);

#endif /* ELSEA_X86_64_VMM64_H */
