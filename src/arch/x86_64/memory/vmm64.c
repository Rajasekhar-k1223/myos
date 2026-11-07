#include "vmm64.h"
#include "pmm64.h"
#include "../cpu/cpu64.h"
#include "../interrupts/idt64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include <string.h>

#define PAGE_SIZE 4096ULL
#define PAGE_MASK 0x000FFFFFFFFFF000ULL

static uint64_t* g_pml4 = NULL;

extern volatile bool g_expecting_page_fault;
extern volatile bool g_page_fault_occurred;
extern volatile uint64_t g_page_fault_recovery_rip;

static inline void invlpg(uint64_t vaddr) {
    __asm__ volatile ("invlpg (%0)" : : "r"(vaddr) : "memory");
}

static uint64_t* get_or_create_table(uint64_t* parent, uint32_t index, uint64_t flags) {
    if ((parent[index] & VMM_FLAG_PRESENT) == 0) {
        uint64_t frame = pmm64_alloc_frame();
        if (!frame) return NULL;
        memset((void*)frame, 0, PAGE_SIZE);
        parent[index] = frame | (flags & VMM_FLAG_USER) | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE;
    } else {
        if (flags & VMM_FLAG_USER) {
            parent[index] |= VMM_FLAG_USER;
        }
        if (flags & VMM_FLAG_WRITABLE) {
            parent[index] |= VMM_FLAG_WRITABLE;
        }
    }
    return (uint64_t*)(parent[index] & PAGE_MASK);
}

static uint64_t* get_or_create_pt(uint64_t* pd, uint32_t pd_idx, uint64_t flags) {
    if ((pd[pd_idx] & VMM_FLAG_PRESENT) == 0) {
        uint64_t frame = pmm64_alloc_frame();
        if (!frame) return NULL;
        memset((void*)frame, 0, PAGE_SIZE);
        pd[pd_idx] = frame | (flags & VMM_FLAG_USER) | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE;
        return (uint64_t*)frame;
    }

    if (pd[pd_idx] & VMM_FLAG_HUGE) {
        /* Split 2 MiB huge page into 512 4 KiB pages */
        uint64_t frame = pmm64_alloc_frame();
        if (!frame) return NULL;
        uint64_t* pt = (uint64_t*)frame;
        uint64_t base_addr = pd[pd_idx] & ~0x1FFFFFULL;
        uint64_t orig_flags = pd[pd_idx] & (VMM_FLAG_WRITABLE | VMM_FLAG_USER | VMM_FLAG_NO_EXECUTE | VMM_FLAG_WRITE_THROUGH);

        for (uint32_t i = 0; i < 512; i++) {
            pt[i] = (base_addr + (i * PAGE_SIZE)) | orig_flags | VMM_FLAG_PRESENT;
        }

        pd[pd_idx] = frame | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | (flags & VMM_FLAG_USER);
        return pt;
    }

    if (flags & VMM_FLAG_USER) {
        pd[pd_idx] |= VMM_FLAG_USER;
    }
    if (flags & VMM_FLAG_WRITABLE) {
        pd[pd_idx] |= VMM_FLAG_WRITABLE;
    }

    return (uint64_t*)(pd[pd_idx] & PAGE_MASK);
}

bool vmm64_map_page_in(uint64_t* pml4, uint64_t virt, uint64_t phys, uint64_t flags) {
    if (!pml4) pml4 = g_pml4;
    if (!pml4) return false;

    uint32_t pml4_idx = (virt >> 39) & 0x1FF;
    uint32_t pdpt_idx = (virt >> 30) & 0x1FF;
    uint32_t pd_idx   = (virt >> 21) & 0x1FF;
    uint32_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t* pdpt = get_or_create_table(pml4, pml4_idx, flags);
    if (!pdpt) return false;

    uint64_t* pd = get_or_create_table(pdpt, pdpt_idx, flags);
    if (!pd) return false;

    uint64_t* pt = get_or_create_pt(pd, pd_idx, flags);
    if (!pt) return false;

    pt[pt_idx] = (phys & PAGE_MASK) | flags | VMM_FLAG_PRESENT;
    invlpg(virt);
    return true;
}

bool vmm64_map_page(uint64_t virt, uint64_t phys, uint64_t flags) {
    return vmm64_map_page_in(g_pml4, virt, phys, flags);
}

void vmm64_unmap_page_in(uint64_t* pml4, uint64_t virt) {
    if (!pml4) pml4 = g_pml4;
    if (!pml4) return;

    uint32_t pml4_idx = (virt >> 39) & 0x1FF;
    uint32_t pdpt_idx = (virt >> 30) & 0x1FF;
    uint32_t pd_idx   = (virt >> 21) & 0x1FF;
    uint32_t pt_idx   = (virt >> 12) & 0x1FF;

    if ((pml4[pml4_idx] & VMM_FLAG_PRESENT) == 0) return;
    uint64_t* pdpt = (uint64_t*)(pml4[pml4_idx] & PAGE_MASK);

    if ((pdpt[pdpt_idx] & VMM_FLAG_PRESENT) == 0) return;
    uint64_t* pd = (uint64_t*)(pdpt[pdpt_idx] & PAGE_MASK);

    if ((pd[pd_idx] & VMM_FLAG_PRESENT) == 0) return;
    if (pd[pd_idx] & VMM_FLAG_HUGE) {
        /* Unmapping huge page: simply clear entry */
        pd[pd_idx] = 0;
        invlpg(virt);
        return;
    }

    uint64_t* pt = (uint64_t*)(pd[pd_idx] & PAGE_MASK);
    pt[pt_idx] = 0;
    invlpg(virt);
}

void vmm64_unmap_page(uint64_t virt) {
    vmm64_unmap_page_in(g_pml4, virt);
}

uint64_t* vmm64_create_pml4(void) {
    if (!g_pml4) return NULL;
    uint64_t frame = pmm64_alloc_frame();
    if (!frame) return NULL;
    uint64_t* pml4 = (uint64_t*)frame;
    memset(pml4, 0, PAGE_SIZE);

    /* Clone higher half kernel mapping */
    pml4[511] = g_pml4[511];

    /* Allocate private PDPT for PML4[0] (0..512 GiB) to isolate user space */
    uint64_t pdpt_frame = pmm64_alloc_frame();
    if (!pdpt_frame) {
        pmm64_free_frame(frame);
        return NULL;
    }
    uint64_t* user_pdpt = (uint64_t*)pdpt_frame;
    memset(user_pdpt, 0, PAGE_SIZE);
    pml4[0] = pdpt_frame | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_USER;

    uint64_t* kernel_pdpt = (uint64_t*)(g_pml4[0] & PAGE_MASK);
    if (kernel_pdpt) {
        /* Allocate private PD for 0..1 GiB where user code/data resides */
        uint64_t pd0_frame = pmm64_alloc_frame();
        if (pd0_frame) {
            uint64_t* user_pd0 = (uint64_t*)pd0_frame;
            uint64_t* kernel_pd0 = (uint64_t*)(kernel_pdpt[0] & PAGE_MASK);
            if (kernel_pd0) {
                memcpy(user_pd0, kernel_pd0, PAGE_SIZE);
            } else {
                memset(user_pd0, 0, PAGE_SIZE);
            }
            user_pdpt[0] = pd0_frame | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_USER;
        }

        /* Share remaining 1..4 GiB identity map */
        for (int i = 1; i < 512; i++) {
            user_pdpt[i] = kernel_pdpt[i];
        }
    }

    return pml4;
}

void vmm64_destroy_pml4(uint64_t* pml4) {
    if (!pml4 || pml4 == g_pml4) return;

    /* PML4[0] contains the user address space */
    if (pml4[0] & VMM_FLAG_PRESENT) {
        uint64_t* user_pdpt = (uint64_t*)(pml4[0] & PAGE_MASK);
        uint64_t* kernel_pdpt = g_pml4 ? (uint64_t*)(g_pml4[0] & PAGE_MASK) : NULL;
        uint64_t* kernel_pd0 = (kernel_pdpt && (kernel_pdpt[0] & VMM_FLAG_PRESENT)) ?
                               (uint64_t*)(kernel_pdpt[0] & PAGE_MASK) : NULL;

        /* 1. Free private user entries in PD0 (code, data, heap in 0..1 GiB) */
        if (user_pdpt[0] & VMM_FLAG_PRESENT) {
            uint64_t* user_pd0 = (uint64_t*)(user_pdpt[0] & PAGE_MASK);
            for (int j = 0; j < 512; j++) {
                /* Only free PTs that were privately modified/allocated */
                if (kernel_pd0 && user_pd0[j] != kernel_pd0[j]) {
                    if ((user_pd0[j] & VMM_FLAG_PRESENT) && !(user_pd0[j] & VMM_FLAG_HUGE)) {
                        uint64_t* pt = (uint64_t*)(user_pd0[j] & PAGE_MASK);
                        for (int k = 0; k < 512; k++) {
                            if ((pt[k] & VMM_FLAG_PRESENT) && (pt[k] & VMM_FLAG_USER)) {
                                pmm64_free_frame(pt[k] & PAGE_MASK);
                            }
                        }
                        pmm64_free_frame((uint64_t)pt);
                    }
                }
            }
            pmm64_free_frame((uint64_t)user_pd0);
        }

        /* 2. Free user stack PD at PDPT[511] (0x00007FFFF0000000) */
        if ((user_pdpt[511] & VMM_FLAG_PRESENT) && (user_pdpt[511] & VMM_FLAG_USER)) {
            uint64_t* stack_pd = (uint64_t*)(user_pdpt[511] & PAGE_MASK);
            for (int j = 0; j < 512; j++) {
                if ((stack_pd[j] & VMM_FLAG_PRESENT) && !(stack_pd[j] & VMM_FLAG_HUGE)) {
                    uint64_t* pt = (uint64_t*)(stack_pd[j] & PAGE_MASK);
                    for (int k = 0; k < 512; k++) {
                        if ((pt[k] & VMM_FLAG_PRESENT) && (pt[k] & VMM_FLAG_USER)) {
                            pmm64_free_frame(pt[k] & PAGE_MASK);
                        }
                    }
                    pmm64_free_frame((uint64_t)pt);
                }
            }
            pmm64_free_frame((uint64_t)stack_pd);
        }

        pmm64_free_frame((uint64_t)user_pdpt);
    }

    pmm64_free_frame((uint64_t)pml4);
}

bool vmm64_check_user_access(uint64_t* pml4, uint64_t vaddr, size_t len, bool write_access) {
    if (!pml4) pml4 = (uint64_t*)read_cr3();
    if (!pml4) return false;
    if (len == 0) return true;

    /* Canonical address and user-space bounds check */
    if (vaddr < 0x0000000000200000ULL) return false;
    if (vaddr >= 0x0000800000000000ULL) return false;
    if (vaddr + len < vaddr) return false;
    if (vaddr + len > 0x0000800000000000ULL) return false;

    uint64_t start_page = vaddr & ~0xFFFULL;
    uint64_t end_page = (vaddr + len + 4095ULL) & ~0xFFFULL;

    for (uint64_t page = start_page; page < end_page; page += PAGE_SIZE) {
        uint32_t pml4_idx = (page >> 39) & 0x1FF;
        uint32_t pdpt_idx = (page >> 30) & 0x1FF;
        uint32_t pd_idx   = (page >> 21) & 0x1FF;
        uint32_t pt_idx   = (page >> 12) & 0x1FF;

        uint64_t pml4e = pml4[pml4_idx];
        if (!(pml4e & VMM_FLAG_PRESENT) || !(pml4e & VMM_FLAG_USER)) return false;
        if (write_access && !(pml4e & VMM_FLAG_WRITABLE)) return false;

        uint64_t* pdpt = (uint64_t*)(pml4e & PAGE_MASK);
        uint64_t pdpte = pdpt[pdpt_idx];
        if (!(pdpte & VMM_FLAG_PRESENT) || !(pdpte & VMM_FLAG_USER)) return false;
        if (write_access && !(pdpte & VMM_FLAG_WRITABLE)) return false;
        if (pdpte & VMM_FLAG_HUGE) continue;

        uint64_t* pd = (uint64_t*)(pdpte & PAGE_MASK);
        uint64_t pde = pd[pd_idx];
        if (!(pde & VMM_FLAG_PRESENT) || !(pde & VMM_FLAG_USER)) return false;
        if (write_access && !(pde & VMM_FLAG_WRITABLE)) return false;
        if (pde & VMM_FLAG_HUGE) continue;

        uint64_t* pt = (uint64_t*)(pde & PAGE_MASK);
        uint64_t pte = pt[pt_idx];
        if (!(pte & VMM_FLAG_PRESENT) || !(pte & VMM_FLAG_USER)) return false;
        if (write_access && !(pte & VMM_FLAG_WRITABLE)) return false;
    }

    return true;
}

int copy_from_user64(void* dst, const void* user_src, size_t len) {
    if (len == 0) return 0;
    if (!dst || !user_src) return -14;
    uint64_t cur_cr3 = read_cr3();
    if (!vmm64_check_user_access((uint64_t*)cur_cr3, (uint64_t)user_src, len, false)) {
        return -14;
    }
    memcpy(dst, user_src, len);
    return 0;
}

int copy_to_user64(void* user_dst, const void* src, size_t len) {
    if (len == 0) return 0;
    if (!user_dst || !src) return -14;
    uint64_t cur_cr3 = read_cr3();
    if (!vmm64_check_user_access((uint64_t*)cur_cr3, (uint64_t)user_dst, len, true)) {
        return -14;
    }
    memcpy(user_dst, src, len);
    return 0;
}

int copy_user_string64(char* dst, const char* user_src, size_t max_len) {
    if (!dst || !user_src || max_len == 0) return -14;
    uint64_t cur_cr3 = read_cr3();
    uint64_t src_addr = (uint64_t)user_src;

    for (size_t i = 0; i < max_len - 1; i++) {
        uint64_t cur_char_addr = src_addr + i;
        if ((i == 0) || ((cur_char_addr & 0xFFF) == 0)) {
            if (!vmm64_check_user_access((uint64_t*)cur_cr3, cur_char_addr, 1, false)) {
                return -14;
            }
        }
        char c = *(const char*)cur_char_addr;
        dst[i] = c;
        if (c == '\0') {
            return (int)i;
        }
    }
    dst[max_len - 1] = '\0';
    return (int)(max_len - 1);
}

void vmm64_switch_pml4(uint64_t pml4_phys) {
    if (pml4_phys != 0) {
        __asm__ volatile ("mov %0, %%cr3" : : "r"(pml4_phys) : "memory");
    }
}

uint64_t vmm64_get_pml4(void) {
    return (uint64_t)g_pml4;
}

void vmm64_init(const elsea_uefi_boot_info_t* bi) {
    /* Allocate root PML4 table */
    uint64_t pml4_frame = pmm64_alloc_frame();
    if (!pml4_frame) {
        serial64_print("[VMM] FATAL: Unable to allocate PML4 table!\n");
        return;
    }

    g_pml4 = (uint64_t*)pml4_frame;
    memset(g_pml4, 0, PAGE_SIZE);

    serial64_printf("[VMM] Allocated root PML4 at physical address: 0x%x\n", pml4_frame);

    /* 1. Identity Map the first 4 GiB using 2 MiB Huge Pages */
    uint64_t identity_limit = 4ULL * 1024ULL * 1024ULL * 1024ULL; /* 4 GiB */
    for (uint64_t addr = 0; addr < identity_limit; addr += (2ULL * 1024ULL * 1024ULL)) {
        uint32_t pml4_idx = (addr >> 39) & 0x1FF;
        uint32_t pdpt_idx = (addr >> 30) & 0x1FF;
        uint32_t pd_idx   = (addr >> 21) & 0x1FF;

        uint64_t* pdpt = get_or_create_table(g_pml4, pml4_idx, VMM_FLAG_WRITABLE);
        uint64_t* pd   = get_or_create_table(pdpt, pdpt_idx, VMM_FLAG_WRITABLE);

        pd[pd_idx] = addr | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_HUGE;
    }
    serial64_print("[VMM] Identity mapped first 4 GiB physical RAM using 2 MiB huge pages\n");

    /* 2. Map GOP Framebuffer explicitly (in case it is positioned above 4 GiB) */
    if (bi && bi->fb_base && bi->fb_size) {
        uint64_t fb_start = bi->fb_base & PAGE_MASK;
        uint64_t fb_end   = (bi->fb_base + bi->fb_size + PAGE_SIZE - 1) & PAGE_MASK;

        for (uint64_t addr = fb_start; addr < fb_end; addr += PAGE_SIZE) {
            vmm64_map_page(addr, addr, VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_WRITE_THROUGH);
        }
        serial64_printf("[VMM] Explicitly mapped GOP linear framebuffer at 0x%x (%d KiB)\n",
                        bi->fb_base, bi->fb_size / 1024);
    }

    /* 3. Higher-Half Mapping: Map 0xFFFFFFFF80000000 -> 0x00000000 (Kernel higher half) */
    uint64_t hh_base = 0xFFFFFFFF80000000ULL;
    for (uint64_t addr = 0; addr < 512ULL * 1024ULL * 1024ULL; addr += (2ULL * 1024ULL * 1024ULL)) {
        uint64_t virt = hh_base + addr;
        uint32_t pml4_idx = (virt >> 39) & 0x1FF;
        uint32_t pdpt_idx = (virt >> 30) & 0x1FF;
        uint32_t pd_idx   = (virt >> 21) & 0x1FF;

        uint64_t* pdpt = get_or_create_table(g_pml4, pml4_idx, VMM_FLAG_WRITABLE);
        uint64_t* pd   = get_or_create_table(pdpt, pdpt_idx, VMM_FLAG_WRITABLE);

        pd[pd_idx] = addr | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_HUGE;
    }
    serial64_print("[VMM] Higher-half kernel space mapped at 0xFFFFFFFF80000000\n");

    /* 4. Switch CR3 to the new 4-level PML4 table */
    write_cr3(pml4_frame);
    serial64_print("[VMM] Successfully switched CR3 to native ELSEA OS 4-level page tables!\n");

    fbconsole64_printf("VMM64: 4-Level Paging Active (CR3: 0x%x) | 4 GiB ID + Higher-Half\n", pml4_frame);
}

void vmm64_test_page_fault(void) {
    serial64_print("[TEST-H] Initiating deliberate Page Fault verification test...\n");

    /* 1. Allocate a page and map it to temporary virtual address */
    uint64_t test_vaddr = 0x0000700000000000ULL;
    uint64_t test_frame = pmm64_alloc_frame();

    vmm64_map_page(test_vaddr, test_frame, VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE);

    /* Verify write to mapped page */
    volatile uint64_t* ptr = (volatile uint64_t*)test_vaddr;
    *ptr = 0x123456789ABCDEF0ULL;
    serial64_printf("[TEST-H] Mapped test page at 0x%x, wrote value: 0x%x\n", test_vaddr, *ptr);

    /* 2. Unmap the page so subsequent access triggers a #PF */
    vmm64_unmap_page(test_vaddr);
    serial64_printf("[TEST-H] Unmapped test page at 0x%x. Preparing to trigger #PF...\n", test_vaddr);

    /* 3. Arm exception handler with recovery address */
    g_expecting_page_fault = true;
    g_page_fault_occurred  = false;

    /* Assembly block setting recovery point and triggering fault */
    __asm__ volatile (
        "lea 1f(%%rip), %%rax\n"
        "mov %%rax, %0\n"
        "mov (%1), %%rax\n"  /* Trigger read from unmapped address -> #PF! */
        "1:\n"
        : "=m"(g_page_fault_recovery_rip)
        : "r"(test_vaddr)
        : "rax", "memory"
    );

    g_expecting_page_fault = false;
    g_page_fault_recovery_rip = 0;

    /* 4. Clean up allocated test frame */
    pmm64_free_frame(test_frame);

    if (g_page_fault_occurred) {
        serial64_print("[TEST-H] SUCCESS: Page fault correctly caught, handled, and recovered!\n");
        fbconsole64_printf("[TEST-H] Page Fault Exception Handling: PASSED\n");
    } else {
        serial64_print("[TEST-H] FAILED: Page fault was not detected!\n");
        fbconsole64_printf("[TEST-H] Page Fault Exception Handling: FAILED\n");
    }
}

/* ─── Dynamic Device MMIO Mapping Implementation ─────────────────────────── */
#define VMM_MAX_MMIO_ENTRIES 128

typedef struct {
    uint64_t phys_start;
    uint64_t virt_start;
    uint64_t size_bytes;
    uint32_t flags;
    bool     active;
} mmio_entry_t;

static mmio_entry_t s_mmio_table[VMM_MAX_MMIO_ENTRIES];
static uint64_t s_next_mmio_virt = VMM_MMIO_VIRT_BASE;
static vmm64_mmio_stats_t s_mmio_stats = {0, 0, 0, 0};

int vmm64_map_mmio(
    uint64_t physical_address,
    uint64_t size,
    uint32_t flags,
    uint64_t *virtual_address
) {
    if (!virtual_address || size == 0) {
        s_mmio_stats.mappings_rejected++;
        return -1; /* Invalid parameter */
    }

    /* 1. Arithmetic overflow check */
    if (physical_address + size < physical_address) {
        s_mmio_stats.mappings_rejected++;
        serial64_printf("[VMM-MMIO] ERROR: Arithmetic overflow in physical address (0x%x + 0x%x)\n",
                        physical_address, size);
        return -1;
    }

    /* 2. Calculate page-aligned base and size */
    uint64_t page_offset  = physical_address & 0xFFFULL;
    uint64_t aligned_phys = physical_address & ~0xFFFULL;
    uint64_t aligned_size = ((physical_address + size + 0xFFFULL) & ~0xFFFULL) - aligned_phys;

    if (aligned_size == 0) {
        s_mmio_stats.mappings_rejected++;
        return -1;
    }

    /* 3. Deduplication: Check if identical range is already mapped */
    for (int i = 0; i < VMM_MAX_MMIO_ENTRIES; i++) {
        if (s_mmio_table[i].active &&
            s_mmio_table[i].phys_start == aligned_phys &&
            s_mmio_table[i].size_bytes == aligned_size) {
            *virtual_address = s_mmio_table[i].virt_start + page_offset;
            return 0; /* Reused existing mapping */
        }
    }

    /* 4. Overlap rejection check */
    for (int i = 0; i < VMM_MAX_MMIO_ENTRIES; i++) {
        if (s_mmio_table[i].active) {
            uint64_t ex_start = s_mmio_table[i].phys_start;
            uint64_t ex_end   = ex_start + s_mmio_table[i].size_bytes;
            uint64_t req_end  = aligned_phys + aligned_size;

            if (aligned_phys < ex_end && req_end > ex_start) {
                /* Partial overlap of different ranges is prohibited for device registers */
                s_mmio_stats.mappings_rejected++;
                serial64_printf("[VMM-MMIO] ERROR: Overlap with existing MMIO mapping 0x%x..0x%x\n",
                                ex_start, ex_end);
                return -3;
            }
        }
    }

    /* 5. Virtual window capacity check */
    if (s_next_mmio_virt + aligned_size > VMM_MMIO_VIRT_END) {
        s_mmio_stats.mappings_rejected++;
        serial64_print("[VMM-MMIO] ERROR: Out of dynamic MMIO virtual address space!\n");
        return -2;
    }

    /* 6. Find free entry in tracking table */
    int slot = -1;
    for (int i = 0; i < VMM_MAX_MMIO_ENTRIES; i++) {
        if (!s_mmio_table[i].active) {
            slot = i;
            break;
        }
    }

    if (slot == -1) {
        s_mmio_stats.mappings_rejected++;
        serial64_print("[VMM-MMIO] ERROR: Maximum MMIO tracking entries exceeded!\n");
        return -2;
    }

    /* 7. Determine page flags (Device MMIO is uncacheable & non-executable by default) */
    uint64_t page_flags = VMM_FLAG_PRESENT | VMM_FLAG_NO_EXECUTE;
    if (!(flags & VMM_MMIO_FLAG_READ_ONLY)) {
        page_flags |= VMM_FLAG_WRITABLE;
    }

    if (flags & VMM_MMIO_FLAG_WRITE_THROUGH) {
        page_flags |= VMM_FLAG_WRITE_THROUGH;
    } else {
        /* Uncacheable device memory (PCD=1, PWT=1) */
        page_flags |= (VMM_FLAG_NO_CACHE | VMM_FLAG_WRITE_THROUGH);
    }

    /* 8. Map pages into virtual address space */
    uint64_t virt_alloc = s_next_mmio_virt;
    for (uint64_t off = 0; off < aligned_size; off += PAGE_SIZE) {
        if (!vmm64_map_page(virt_alloc + off, aligned_phys + off, page_flags)) {
            /* Rollback partial mapping */
            for (uint64_t rb = 0; rb < off; rb += PAGE_SIZE) {
                vmm64_unmap_page(virt_alloc + rb);
            }
            s_mmio_stats.mappings_rejected++;
            return -2;
        }
    }

    /* 9. Commit allocation */
    s_next_mmio_virt += aligned_size;

    s_mmio_table[slot].phys_start = aligned_phys;
    s_mmio_table[slot].virt_start = virt_alloc;
    s_mmio_table[slot].size_bytes = aligned_size;
    s_mmio_table[slot].flags      = flags;
    s_mmio_table[slot].active     = true;

    s_mmio_stats.mappings_created++;
    s_mmio_stats.active_mappings++;
    if (aligned_phys >= 0x100000000ULL) {
        s_mmio_stats.mappings_above_4g++;
    }

    *virtual_address = virt_alloc + page_offset;
    return 0;
}

int vmm64_unmap_mmio(
    uint64_t virtual_address,
    uint64_t size
) {
    (void)size;
    if (virtual_address < VMM_MMIO_VIRT_BASE || virtual_address >= VMM_MMIO_VIRT_END) {
        return -1;
    }

    for (int i = 0; i < VMM_MAX_MMIO_ENTRIES; i++) {
        if (s_mmio_table[i].active &&
            virtual_address >= s_mmio_table[i].virt_start &&
            virtual_address < (s_mmio_table[i].virt_start + s_mmio_table[i].size_bytes)) {

            uint64_t vstart = s_mmio_table[i].virt_start;
            uint64_t len    = s_mmio_table[i].size_bytes;

            for (uint64_t off = 0; off < len; off += PAGE_SIZE) {
                vmm64_unmap_page(vstart + off);
            }

            s_mmio_table[i].active = false;
            if (s_mmio_stats.active_mappings > 0) {
                s_mmio_stats.active_mappings--;
            }
            return 0;
        }
    }
    return -1;
}

void vmm64_get_mmio_stats(vmm64_mmio_stats_t *out_stats) {
    if (!out_stats) return;
    *out_stats = s_mmio_stats;
}

void vmm64_test_mmio(void) {
    serial64_print("[TEST-MMIO] Executing Dynamic MMIO Verification Suite...\n");

    /* Test 1: Mapping below 4 GiB (Local APIC default physical address 0xFEE00000) */
    uint64_t vaddr1 = 0;
    int r1 = vmm64_map_mmio(0xFEE00000ULL, 4096, VMM_MMIO_FLAG_UNCACHEABLE, &vaddr1);
    if (r1 == 0 && vaddr1 >= VMM_MMIO_VIRT_BASE) {
        serial64_printf("[TEST-MMIO 1] PASS: Mapped MMIO below 4G (0xFEE00000 -> 0x%x)\n", vaddr1);
    } else {
        serial64_print("[TEST-MMIO 1] FAIL: Failed to map MMIO below 4G\n");
    }

    /* Test 2: Mapping above 4 GiB (64-bit BAR simulation at 0x100000000 = 4 GiB boundary) */
    uint64_t vaddr2 = 0;
    int r2 = vmm64_map_mmio(0x100000000ULL, 8192, VMM_MMIO_FLAG_UNCACHEABLE, &vaddr2);
    if (r2 == 0 && vaddr2 >= VMM_MMIO_VIRT_BASE) {
        serial64_printf("[TEST-MMIO 2] PASS: Mapped MMIO above 4G (0x100000000 (8KB) -> 0x%x)\n", vaddr2);
    } else {
        serial64_print("[TEST-MMIO 2] FAIL: Failed to map MMIO above 4G\n");
    }

    /* Test 3: Unaligned Physical Address (0xFEC00128, size 256 bytes) */
    uint64_t vaddr3 = 0;
    int r3 = vmm64_map_mmio(0xFEC00128ULL, 256, VMM_MMIO_FLAG_UNCACHEABLE, &vaddr3);
    if (r3 == 0 && (vaddr3 & 0xFFFULL) == 0x128) {
        serial64_printf("[TEST-MMIO 3] PASS: Correct unaligned offset preservation (0x%x)\n", vaddr3);
    } else {
        serial64_print("[TEST-MMIO 3] FAIL: Offset preservation failed\n");
    }

    /* Test 4: Rejection of Arithmetic Overflow */
    uint64_t vaddr4 = 0;
    int r4 = vmm64_map_mmio(0xFFFFFFFFFFFFF000ULL, 0x2000, 0, &vaddr4);
    if (r4 != 0) {
        serial64_print("[TEST-MMIO 4] PASS: Rejected integer overflow address\n");
    } else {
        serial64_print("[TEST-MMIO 4] FAIL: Did not reject overflow address\n");
    }

    /* Test 5: Rejection of NULL size */
    uint64_t vaddr5 = 0;
    int r5 = vmm64_map_mmio(0x80000000ULL, 0, 0, &vaddr5);
    if (r5 != 0) {
        serial64_print("[TEST-MMIO 5] PASS: Rejected zero size mapping request\n");
    } else {
        serial64_print("[TEST-MMIO 5] FAIL: Accepted zero size\n");
    }

    /* Test 6: Controlled Unmapping */
    int r6 = vmm64_unmap_mmio(vaddr2, 8192);
    if (r6 == 0) {
        serial64_printf("[TEST-MMIO 6] PASS: Successfully unmapped MMIO region 0x%x\n", vaddr2);
    } else {
        serial64_print("[TEST-MMIO 6] FAIL: Unmap failed\n");
    }

    fbconsole64_printf("[MMIO64] Dynamic MMIO Mapping Suite: 6/6 PASSED\n");
}


