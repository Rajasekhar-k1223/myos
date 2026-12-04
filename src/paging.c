#include "paging.h"
#include "pmm.h"
#include "string.h"
#include "kernel.h"
#include "apic.h"
#include "idt.h"

// 1024 entries * 4 bytes = 4096 bytes (1 frame)
uint32_t* kernel_page_directory;

/* Bit 9 is software-available in present PTEs and reserved by this kernel
 * as the copy-on-write marker. Swap uses the same bit only in non-present PTEs. */
#define PTE_COW 0x200u
#define PTE_USER 0x004u
#define PTE_WRITABLE 0x002u
#define PTE_BORROWED 0x400u

/* Number of live user PTE mappings participating in COW for each frame. */
static uint8_t cow_refs[PMM_MAX_FRAMES];

static inline uint8_t cow_ref_read(uint32_t frame) {
    return __sync_val_compare_and_swap(&cow_refs[frame], 0, 0);
}

static void cow_ref_add_mapping(uint32_t frame) {
    if (frame >= PMM_MAX_FRAMES) {
        extern void com1_print(const char*);
        com1_print("[PAGING] FATAL: COW reference requested for unmanaged frame.\n");
        for (;;) asm volatile("cli; hlt");
    }
    uint8_t old_value, new_value;
    do {
        old_value = cow_ref_read(frame);
        if (old_value == 255u) {
            /* Saturating silently would under-count live mappings and could
             * free a frame while a process still references it. Fail-stop. */
            extern void com1_print(const char*);
            com1_print("[PAGING] FATAL: COW mapping reference limit exceeded.\n");
            for (;;) asm volatile("cli; hlt");
        }
        /* A page enters COW with two owners: parent and newly-created child. */
        new_value = old_value ? (uint8_t)(old_value + 1u) : 2u;
    } while (!__sync_bool_compare_and_swap(&cow_refs[frame],
                                            old_value, new_value));
}

static void cow_ref_set(uint32_t frame, uint8_t value) {
    __sync_lock_test_and_set(&cow_refs[frame], value);
}

void cow_inc(uint32_t phys_addr) {
    uint32_t frame = phys_addr >> 12;
    if (frame < PMM_MAX_FRAMES) cow_ref_add_mapping(frame);
}

void cow_dec(uint32_t phys_addr) {
    uint32_t frame = phys_addr >> 12;
    if (frame >= PMM_MAX_FRAMES) return;

    uint8_t old_value;
    do {
        old_value = cow_ref_read(frame);
        if (!old_value) return;
    } while (!__sync_bool_compare_and_swap(&cow_refs[frame],
                                            old_value,
                                            (uint8_t)(old_value - 1u)));
    if (old_value == 1u)
        pmm_free_frame((void*)(uintptr_t)(frame * PMM_FRAME_SIZE));
}

int cow_count(uint32_t phys_addr) {
    uint32_t frame = phys_addr >> 12;
    return (frame < PMM_MAX_FRAMES) ? (int)cow_ref_read(frame) : 0;
}

uint32_t* paging_get_current_dir(void) {
    uint32_t cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    if (!(cr0 & 0x80000000)) return kernel_page_directory;
    uint32_t cr3;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    return (uint32_t*)(uintptr_t)(cr3 & ~0xFFFu);
}

/* Internal checked mapper. A failed page-table allocation leaves the
 * directory unchanged and never dereferences a null physical frame. */
static int paging_map_page_in(uint32_t* dir, uint32_t virt,
                              uint32_t phys, uint32_t flags) {
    if (!dir || ((virt | phys) & 0xFFFu))
        return 0;

    uint32_t pdindex = virt >> 22;
    uint32_t ptindex = (virt >> 12) & 0x03FFu;

    if (!(dir[pdindex] & 1u)) {
        uint32_t* pt = (uint32_t*)pmm_alloc_frame();
        if (!pt) return 0;
        memset(pt, 0, PMM_FRAME_SIZE);
        dir[pdindex] = (uint32_t)(uintptr_t)pt |
                       3u | ((flags & PTE_USER) ? PTE_USER : 0u);
    } else if ((flags & PTE_USER) && !(dir[pdindex] & PTE_USER)) {
        /* Do not expose a shared supervisor page table to user mode. */
        uint32_t* old_pt = (uint32_t*)(uintptr_t)(dir[pdindex] & ~0xFFFu);
        uint32_t* new_pt = (uint32_t*)pmm_alloc_frame();
        if (!new_pt) return 0;
        memcpy(new_pt, old_pt, PMM_FRAME_SIZE);
        dir[pdindex] = (uint32_t)(uintptr_t)new_pt | 7u;
    }

    uint32_t* pt = (uint32_t*)(uintptr_t)(dir[pdindex] & ~0xFFFu);
    pt[ptindex] = phys | (flags & 0xFFFu) | 1u;
    return 1;
}

int paging_is_user_page_mapped(uint32_t virt) {
    uint32_t* dir = paging_get_current_dir();
    if (!dir) return 0;
    uint32_t pde = dir[virt >> 22];
    if (!(pde & 1u)) return 0;
    uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
    uint32_t pte = pt[(virt >> 12) & 0x03FFu];
    return (pte & 0x005u) == 0x005u;
}

/* Validate an entire user range before the kernel reads from it. Use 64-bit
 * end arithmetic so a range wrapping past 4 GiB cannot pass validation. */
int paging_user_range_readable(uint32_t address, uint32_t length) {
    if (length == 0) return 1;
    uint64_t end = (uint64_t)address + length;
    if (end > 0x100000000ULL) return 0;

    uint32_t* dir = paging_get_current_dir();
    if (!dir) return 0;
    uint64_t page = (uint64_t)(address & ~0xFFFu);
    for (; page < end; page += PMM_FRAME_SIZE) {
        uint32_t pd_index = (uint32_t)(page >> 22);
        uint32_t pt_index = ((uint32_t)page >> 12) & 0x03FFu;
        uint32_t pde = dir[pd_index];
        if (!(pde & 1u) || !(pde & PTE_USER)) return 0;
        uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
        uint32_t pte = pt[pt_index];
        if (!(pte & 1u) || !(pte & PTE_USER)) return 0;
    }
    return 1;
}

/* Resolve one present user COW page before the kernel writes into it.
 * This is used by syscall output-buffer validation as well as the hardware
 * page-fault path, so both paths share exactly the same frame accounting. */
static int paging_resolve_user_cow_page(uint32_t virt) {
    uint32_t* dir = paging_get_current_dir();
    if (!dir) return 0;

    uint32_t pd_index = virt >> 22;
    uint32_t pt_index = (virt >> 12) & 0x03FFu;
    uint32_t pde = dir[pd_index];
    if (!(pde & 1u) || !(pde & PTE_USER) || !(pde & PTE_WRITABLE))
        return 0;

    uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
    uint32_t pte = pt[pt_index];
    if (!(pte & 1u) || !(pte & PTE_USER)) return 0;
    if (pte & PTE_WRITABLE) return 1;
    if (!(pte & PTE_COW) || (pte & PTE_BORROWED)) return 0;

    uint32_t phys = pte & ~0xFFFu;
    uint32_t frame = phys >> 12;
    if (frame >= PMM_MAX_FRAMES) return 0;

    uint8_t refs = cow_ref_read(frame);
    if (!refs) return 0;

    if (refs > 1u) {
        void* new_frame_ptr = pmm_alloc_frame();
        if (!new_frame_ptr) return 0;
        uint32_t new_phys = (uint32_t)(uintptr_t)new_frame_ptr;
        memcpy(new_frame_ptr, (const void*)(uintptr_t)phys, PMM_FRAME_SIZE);
        cow_dec(phys);

        uint32_t new_frame = new_phys >> 12;
        cow_ref_set(new_frame, 0);
        pte = new_phys | ((pte & 0xFFFu) & ~PTE_COW) | PTE_WRITABLE;
    } else {
        /* The current mapping is the sole remaining owner; no copy needed. */
        cow_ref_set(frame, 0);
        pte = (pte & ~PTE_COW) | PTE_WRITABLE;
    }

    pt[pt_index] = pte;
    uint32_t page_addr = virt & ~0xFFFu;
    asm volatile("invlpg (%0)" :: "r"(page_addr) : "memory");
    return 1;
}

/* Validate an entire output range. COW pages are made private first; invalid,
 * supervisor, read-only and borrowed-COW mappings are rejected. The 64-bit
 * end calculation prevents a range wrapping past 4 GiB from being accepted. */
int paging_user_range_writable(uint32_t address, uint32_t length) {
    if (length == 0) return 1;
    uint64_t end = (uint64_t)address + length;
    if (end > 0x100000000ULL) return 0;

    uint64_t page = (uint64_t)(address & ~0xFFFu);
    for (; page < end; page += PMM_FRAME_SIZE) {
        uint32_t virt = (uint32_t)page;
        uint32_t* dir = paging_get_current_dir();
        if (!dir) return 0;
        uint32_t pde = dir[virt >> 22];
        if (!(pde & 1u) || !(pde & PTE_USER) ||
            !(pde & PTE_WRITABLE)) return 0;

        uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
        uint32_t pte = pt[(virt >> 12) & 0x03FFu];
        if (!(pte & 1u) || !(pte & PTE_USER)) return 0;
        if (!(pte & PTE_WRITABLE) &&
            !paging_resolve_user_cow_page(virt))
            return 0;
    }
    return 1;
}

/* Apply final write permission to a present user mapping after the ELF
 * loader has finished copying file contents. A remaining COW mapping stays
 * COW when the segment is writable; it must never bypass reference tracking. */
int paging_set_user_page_writable(uint32_t virt, int writable) {
    uint32_t* dir = paging_get_current_dir();
    if (!dir) return 0;
    uint32_t pde = dir[virt >> 22];
    if (!(pde & 1u) || !(pde & PTE_USER)) return 0;
    uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
    uint32_t index = (virt >> 12) & 0x03FFu;
    uint32_t pte = pt[index];
    if (!(pte & 1u) || !(pte & PTE_USER)) return 0;

    if (writable) {
        if (!(pte & PTE_COW)) pte |= PTE_WRITABLE;
    } else {
        pte &= ~(PTE_WRITABLE | PTE_COW);
    }
    pt[index] = pte;
    asm volatile("invlpg (%0)" :: "r"(virt) : "memory");
    return 1;
}

int paging_try_map_page(uint32_t virt, uint32_t phys, uint32_t flags) {
    return paging_map_page_in(paging_get_current_dir(), virt, phys, flags);
}

void paging_map_page(uint32_t virt, uint32_t phys, uint32_t flags) {
    (void)paging_try_map_page(virt, phys, flags);
}

/* Remove a user mapping. release_frame is used only for mappings whose
 * physical frame is owned by the caller (for example, mmap rollback). */
int paging_unmap_user_page(uint32_t virt, int release_frame) {
    if (virt & 0xFFFu) return 0;
    uint32_t* dir = paging_get_current_dir();
    if (!dir) return 0;

    uint32_t pdindex = virt >> 22;
    uint32_t ptindex = (virt >> 12) & 0x03FFu;
    uint32_t pde = dir[pdindex];
    if (!(pde & 1u) || !(pde & PTE_USER)) return 0;

    uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
    uint32_t pte = pt[ptindex];
    if (!(pte & 1u) || !(pte & PTE_USER)) return 0;

    pt[ptindex] = 0;
    asm volatile("invlpg (%0)" :: "r"(virt) : "memory");

    if (release_frame && !(pte & PTE_BORROWED)) {
        uint32_t phys = pte & ~0xFFFu;
        if (cow_count(phys) > 0) cow_dec(phys);
        else pmm_free_frame((void*)(uintptr_t)phys);
    }

    /* A user page table can also contain copied supervisor mappings. Free
     * it only when every entry is absent. */
    for (uint32_t i = 0; i < 1024u; ++i)
        if (pt[i] & 1u) return 1;

    pmm_free_frame(pt);
    dir[pdindex] = 0;
    return 1;
}

int paging_init(void) {
    kernel_page_directory = 0;
    uint32_t* new_dir = (uint32_t*)pmm_alloc_frame();
    if (!new_dir) return 0;
    memset(new_dir, 0, PMM_FRAME_SIZE);
    kernel_page_directory = new_dir;

    /* Identity-map physical RAM below the 3 GiB MMIO split. Use 64-bit
     * arithmetic so a 4 GiB memory map cannot wrap the byte count to zero. */
    uint64_t top64 = (uint64_t)pmm_get_max_frames() * PMM_FRAME_SIZE;
    if (top64 > 0xC0000000ULL) top64 = 0xC0000000ULL;
    uint32_t top = (uint32_t)top64;
    extern void com1_print(const char*);
    com1_print("[PAGING] Starting RAM identity map.\n");
    for (uint32_t addr = 0; addr < top; addr += PMM_FRAME_SIZE) {
        if (!paging_map_page_in(kernel_page_directory, addr, addr, 3u))
            return 0;
        if (addr && (addr & 0x03FFFFFFu) == 0)
            com1_print("[PAGING] Mapped another 64 MiB.\n");
    }
    com1_print("[PAGING] RAM identity map complete.\n");

    /* Identity-map the complete framebuffer range without 32-bit addition
     * overflow. The framebuffer may live in the upper MMIO portion. */
    com1_print("[PAGING] Mapping framebuffer.\n");
    extern uint32_t vesa_get_fb_addr(void);
    extern uint32_t vesa_get_fb_size(void);
    uint32_t fb_base = vesa_get_fb_addr();
    uint64_t fb_end = (uint64_t)fb_base + vesa_get_fb_size();
    if (fb_base && fb_end > fb_base) {
        if (fb_end > 0x100000000ULL) fb_end = 0x100000000ULL;
        uint64_t page = (uint64_t)(fb_base & ~0xFFFu);
        fb_end = (fb_end + 0xFFFu) & ~0xFFFULL;
        if (fb_end > 0x100000000ULL) fb_end = 0x100000000ULL;
        for (; page < fb_end; page += PMM_FRAME_SIZE) {
            if (!paging_map_page_in(kernel_page_directory,
                                    (uint32_t)page, (uint32_t)page, 3u))
                return 0;
        }
    }

    com1_print("[PAGING] Framebuffer mapping complete.\n");

    /* Map the LAPIC physical address reported by ACPI MADT (fall back to
     * the architectural default when firmware data is unavailable). */
    extern uint32_t local_apic_base;
    uint32_t lapic_base = local_apic_base ? local_apic_base : 0xFEE00000u;
    lapic_base &= ~0xFFFu;

    /* LAPIC and TPM MMIO mappings required by AP startup and TPM access. */
    if (!paging_map_page_in(kernel_page_directory, lapic_base,
                            lapic_base, 3u) ||
        !paging_map_page_in(kernel_page_directory, 0xFED40000u,
                            0xFED40000u, 3u) ||
        !paging_map_page_in(kernel_page_directory, 0xFED41000u,
                            0xFED41000u, 3u))
        return 0;

    com1_print("[PAGING] Installing page directory.\n");
    asm volatile("mov %0, %%cr3" ::
                 "r"((uint32_t)(uintptr_t)kernel_page_directory) : "memory");
    uint32_t cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80010000u; /* Enable paging and supervisor write protection. */
    asm volatile("mov %0, %%cr0" :: "r"(cr0) : "memory");
    com1_print("[PAGING] Paging enabled.\n");
    return 1;
}

/* Create a clean user address space that shares only supervisor kernel
 * page tables. Unlike fork/clone, it never inherits old process user pages. */
uint32_t* paging_create_user_directory(void) {
    if (!kernel_page_directory) return 0;
    uint32_t* dir = (uint32_t*)pmm_alloc_frame();
    if (!dir) return 0;
    memset(dir, 0, PMM_FRAME_SIZE);
    for (uint32_t i = 0; i < 1024u; ++i) {
        if (kernel_page_directory[i] & 1u)
            dir[i] = kernel_page_directory[i];
    }
    return dir;
}

uint32_t* paging_clone_directory(void) {
    uint32_t* active_dir = paging_get_current_dir();
    if (!active_dir || !kernel_page_directory) return 0;

    uint32_t* dir = (uint32_t*)pmm_alloc_frame();
    if (!dir) return 0;
    memset(dir, 0, PMM_FRAME_SIZE);

    /* Allocate all private page tables before changing any parent PTE. This
     * makes allocation failure rollback straightforward and leaves the
     * parent's address space untouched. */
    for (uint32_t i = 0; i < 1024u; ++i) {
        if (!(active_dir[i] & 1u)) continue;

        int is_kernel_shared = (kernel_page_directory[i] & 1u) &&
                               !(active_dir[i] & PTE_USER) &&
                               ((active_dir[i] & ~0xFFFu) ==
                                (kernel_page_directory[i] & ~0xFFFu));
        if (is_kernel_shared) {
            dir[i] = kernel_page_directory[i];
            continue;
        }

        uint32_t* child_pt = (uint32_t*)pmm_alloc_frame();
        if (!child_pt) {
            for (uint32_t j = 0; j < i; ++j) {
                if ((dir[j] & 1u) &&
                    (!(kernel_page_directory[j] & 1u) ||
                     ((dir[j] & ~0xFFFu) !=
                      (kernel_page_directory[j] & ~0xFFFu))))
                    pmm_free_frame((void*)(uintptr_t)(dir[j] & ~0xFFFu));
            }
            pmm_free_frame(dir);
            return 0;
        }
        memset(child_pt, 0, PMM_FRAME_SIZE);
        dir[i] = (uint32_t)(uintptr_t)child_pt | (active_dir[i] & 0xFFFu);
    }

    /* Validate ownership before touching parent PTEs or reference counts.
     * Device/MMIO mappings are explicitly borrowed and are copied verbatim. */
    for (uint32_t i = 0; i < 1024u; ++i) {
        if (!(dir[i] & 1u)) continue;
        if ((kernel_page_directory[i] & 1u) &&
            !(active_dir[i] & PTE_USER) &&
            ((active_dir[i] & ~0xFFFu) ==
             (kernel_page_directory[i] & ~0xFFFu)))
            continue;
        uint32_t* src_pt = (uint32_t*)(uintptr_t)(active_dir[i] & ~0xFFFu);
        for (uint32_t j = 0; j < 1024u; ++j) {
            uint32_t pte = src_pt[j];
            if (!(pte & 1u) || !(pte & PTE_USER) ||
                (pte & PTE_BORROWED))
                continue;
            if (((pte & ~0xFFFu) >> 12) >= PMM_MAX_FRAMES) {
                for (uint32_t k = 0; k < 1024u; ++k) {
                    if (!(dir[k] & 1u)) continue;
                    if ((kernel_page_directory[k] & 1u) &&
                        !(active_dir[k] & PTE_USER) &&
                        ((dir[k] & ~0xFFFu) ==
                         (kernel_page_directory[k] & ~0xFFFu)))
                        continue;
                    pmm_free_frame((void*)(uintptr_t)(dir[k] & ~0xFFFu));
                }
                pmm_free_frame(dir);
                return 0;
            }
        }
    }

    /* Clone private tables. Only writable owned user mappings become COW;
     * borrowed device mappings are shared verbatim without PMM ownership. */
    for (uint32_t i = 0; i < 1024u; ++i) {
        if (!(dir[i] & 1u)) continue;
        if ((kernel_page_directory[i] & 1u) &&
            !(active_dir[i] & PTE_USER) &&
            ((active_dir[i] & ~0xFFFu) ==
             (kernel_page_directory[i] & ~0xFFFu)))
            continue;

        uint32_t* src_pt = (uint32_t*)(uintptr_t)(active_dir[i] & ~0xFFFu);
        uint32_t* dst_pt = (uint32_t*)(uintptr_t)(dir[i] & ~0xFFFu);
        for (uint32_t j = 0; j < 1024u; ++j) {
            uint32_t pte = src_pt[j];
            if ((pte & 1u) && (pte & PTE_USER) &&
                !(pte & PTE_BORROWED)) {
                uint32_t frame = (pte & ~0xFFFu) >> 12;
                /* Every PMM-owned user frame shared by parent and child needs
                 * lifetime accounting, including immutable read-only pages. */
                cow_ref_add_mapping(frame);
                if ((pte & PTE_WRITABLE) || (pte & PTE_COW)) {
                    pte = (pte & ~PTE_WRITABLE) | PTE_COW;
                    src_pt[j] = pte;
                }
            }
            dst_pt[j] = pte;
        }
    }

    /* Parent PTEs changed from writable to read-only: invalidate locally and
     * on APs before the parent can resume. */
    asm volatile("mov %%cr3, %%eax; mov %%eax, %%cr3"
                 ::: "eax", "memory");
    if (!apic_send_tlb_shootdown()) {
        extern void com1_print(const char*);
        com1_print("[PAGING] FATAL: TLB shootdown acknowledgement timed out. Halting.\n");
        for (;;) asm volatile("cli; hlt");
    }
    return dir;
}


/* Destroy an inactive address space. The caller must first ensure that no
 * CPU has it loaded in CR3 or references its task context. CR3 switches flush
 * each CPU's local non-global TLB before this function may be called. */
int paging_destroy_directory(uint32_t* dir) {
    if (!dir || dir == kernel_page_directory || dir == paging_get_current_dir())
        return 0;

    for (uint32_t i = 0; i < 1024u; ++i) {
        uint32_t pde = dir[i];
        if (!(pde & 1u)) continue;

        /* Kernel page tables are shared by pointer and must never be freed
         * from a process address space. */
        if ((kernel_page_directory[i] & 1u) &&
            !(pde & PTE_USER) &&
            ((pde & ~0xFFFu) == (kernel_page_directory[i] & ~0xFFFu)))
            continue;

        uint32_t* pt = (uint32_t*)(uintptr_t)(pde & ~0xFFFu);
        for (uint32_t j = 0; j < 1024u; ++j) {
            uint32_t pte = pt[j];
            if (!(pte & 1u) || !(pte & PTE_USER) ||
                (pte & PTE_BORROWED)) continue;
            uint32_t phys = pte & ~0xFFFu;
            if (cow_count(phys) > 0)
                cow_dec(phys);
            else
                pmm_free_frame((void*)(uintptr_t)phys);
        }
        pmm_free_frame(pt);
    }
    pmm_free_frame(dir);
    return 1;
}

/* IPI handler for TLB shootdown (vector 0x3E) — flushes local TLB and ACKs. */
static void tlb_shootdown_handler(struct registers* r) {
    (void)r;
    asm volatile("mov %%cr3, %%eax; mov %%eax, %%cr3" ::: "eax", "memory");
    apic_tlb_shootdown_ack();
    apic_eoi();
}

void paging_register_tlb_handler(void) {
    register_interrupt_handler(0x3E, tlb_shootdown_handler);
}

void paging_switch_directory(uint32_t* dir) {
    /* CR3 changes alter the address-space view; keep surrounding memory
     * accesses ordered with respect to the hardware page-table switch. */
    asm volatile("mov %0, %%cr3" :: "r"(dir) : "memory");
}

/* Page fault handler — hooked from ISR 14 */
void paging_page_fault_handler(uint32_t fault_addr, uint32_t error_code, struct registers* regs) {
    extern void task_exit(void);

    /* Check for swap-backed page (present=0, bit9=1) */
    {
        uint32_t pde_idx = fault_addr >> 22;
        uint32_t pte_idx = (fault_addr >> 12) & 0x3FF;
        uint32_t* pd = paging_get_current_dir();
        if ((pd[pde_idx] & 1) && !(error_code & 1)) {
            uint32_t* pt = (uint32_t*)(pd[pde_idx] & ~0xFFF);
            uint32_t pte = pt[pte_idx];
            if (!(pte & 1) && (pte & (1 << 9))) {
                extern void swap_handle_fault(uint32_t);
                swap_handle_fault(fault_addr);
                return;
            }
        }
    }

    if (!(error_code & 2)) {
        extern void com1_print(const char*);
        extern void com1_print_hex(uint32_t);
        com1_print("\n[PAGING] Read fault at "); com1_print_hex(fault_addr);
        com1_print(" (err="); com1_print_hex(error_code); com1_print(")");
        if (regs) {
            com1_print(" EIP="); com1_print_hex(regs->eip);
            com1_print(" CS="); com1_print_hex(regs->cs);
        }
        /* Print task name */
        {
            extern const char* task_current_name(void);
            const char* tname = task_current_name();
            if (tname) { com1_print(" task="); com1_print(tname); }
        }
        com1_print("\n");
        task_exit(); return;
    }

    /* Write fault — COW handling */
    uint32_t pde_idx = fault_addr >> 22;
    uint32_t pte_idx = (fault_addr >> 12) & 0x3FF;
    uint32_t* pd = paging_get_current_dir();

    if (!(pd[pde_idx] & 1)) { 
        extern void com1_print(const char*);
        extern void com1_print_hex(uint32_t);
        com1_print("\n[PAGING] Write fault (PDE missing) at "); com1_print_hex(fault_addr);
        if (regs) { com1_print(" EIP="); com1_print_hex(regs->eip); }
        com1_print("\n");
        task_exit(); return; 
    }
    uint32_t* pt = (uint32_t*)(pd[pde_idx] & ~0xFFF);
    uint32_t pte  = pt[pte_idx];
    if (!(pte & 1))           { 
        extern void com1_print(const char*);
        extern void com1_print_hex(uint32_t);
        com1_print("\n[PAGING] Write fault (PTE missing) at "); com1_print_hex(fault_addr); com1_print("\n");
        task_exit(); return; 
    }

    /* A write to a present read-only page is only recoverable when the
     * PTE carries our explicit COW marker. Never make arbitrary read-only
     * code/data pages writable just because they faulted on a write. */
    if (!(error_code & 1u) || !(pte & PTE_COW)) {
        task_exit();
        return;
    }

    /* The shared resolver also services kernel-originated writes after
     * syscall validation. A malformed COW mapping terminates the task safely. */
    if (!paging_resolve_user_cow_page(fault_addr)) {
        task_exit();
        return;
    }
}
