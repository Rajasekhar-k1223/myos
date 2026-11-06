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

