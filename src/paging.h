#ifndef PAGING_H
#define PAGING_H

/* Mark user mappings that refer to device/MMIO memory not owned by PMM. */
#define PAGING_PAGE_BORROWED 0x400u

#include <stdint.h>

int paging_init(void);
void paging_map_page(uint32_t virt, uint32_t phys, uint32_t flags);
int paging_try_map_page(uint32_t virt, uint32_t phys, uint32_t flags);
int paging_unmap_user_page(uint32_t virt, int release_frame);
int paging_is_user_page_mapped(uint32_t virt);
int paging_user_range_readable(uint32_t address, uint32_t length);
int paging_user_range_writable(uint32_t address, uint32_t length);
int paging_set_user_page_writable(uint32_t virt, int writable);
void paging_switch_directory(uint32_t* dir);
struct registers;
void paging_page_fault_handler(uint32_t fault_addr, uint32_t error_code, struct registers* regs);
void paging_register_tlb_handler(void);
uint32_t* paging_clone_directory(void);
uint32_t* paging_create_user_directory(void);
int paging_destroy_directory(uint32_t* dir);

void cow_inc(uint32_t phys_addr);
void cow_dec(uint32_t phys_addr);
int  cow_count(uint32_t phys_addr);

#endif
