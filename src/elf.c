#include "elf.h"
#include "tar.h"
#include "paging.h"
#include "pmm.h"
#include "string.h"
#include "kernel.h"
#include "task.h"

extern uint32_t* kernel_page_directory;

static void elf_boot_diag(const char* message) {
    extern void com1_print(const char*);
    com1_print("[ELF] ");
    com1_print(message);
    com1_print("\n");
}

static uint32_t elf_disable_local_preemption(void) {
    uint32_t flags;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

static void elf_restore_local_preemption(uint32_t flags) {
    if (flags & (1u << 9))
        __asm__ volatile("sti" ::: "memory");
}

static void elf_abort_user_load(uint32_t* old_dir, uint32_t* new_dir,
                                uint32_t irq_flags) {
    paging_switch_directory(old_dir);
    paging_destroy_directory(new_dir);
    elf_restore_local_preemption(irq_flags);
}

/* Allocate, clear, and map one user page. Keep the physical frame allocated
 * only after the page-table mapping succeeds. */
static int elf_map_zero_page(uint32_t virt) {
    /* PT_LOAD segments can share a boundary page. Do not allocate and replace
     * an already-installed user page when that happens. */
    if (paging_is_user_page_mapped(virt)) return 1;
    void* frame = pmm_alloc_frame();
    if (!frame) return 0;
    memset(frame, 0, PMM_FRAME_SIZE);
    if (!paging_try_map_page(virt, (uint32_t)(uintptr_t)frame, 7u)) {
        pmm_free_frame(frame);
        return 0;
    }
    return 1;
}


#define ELF_ET_EXEC 2u
#define ELF_PT_TLS  7u
#define ELF_PF_X    1u
#define ELF_USER_LIMIT 0xB0000000u
#define ELF_STACK_BASE 0xAFFFE000u

/* Validate all file-backed ranges and virtual address arithmetic before the
 * loader dereferences a program header or allocates user mappings. This loader
 * currently supports fixed-address i386 ET_EXEC images, not PIE/ET_DYN. */
static int elf_validate_image(const uint8_t* data, size_t size,
                              const Elf32_Ehdr** out_header,
                              const Elf32_Phdr** out_phdrs) {
    if (!data || size < sizeof(Elf32_Ehdr)) return 0;

    const Elf32_Ehdr* h = (const Elf32_Ehdr*)data;
    if (h->e_ident_mag != ELF_MAGIC ||
        h->e_ident_class != 1u ||       /* ELFCLASS32 */
        h->e_ident_data != 1u ||        /* little-endian */
        h->e_ident_version != 1u ||
        h->e_type != ELF_ET_EXEC ||
        h->e_machine != 3u ||           /* EM_386 */
        h->e_version != 1u ||
        h->e_ehsize != sizeof(Elf32_Ehdr) ||
        h->e_phentsize != sizeof(Elf32_Phdr) ||
        h->e_phnum == 0)
        return 0;

    uint64_t ph_end = (uint64_t)h->e_phoff +
                      (uint64_t)h->e_phnum * h->e_phentsize;
    if (h->e_phoff < sizeof(Elf32_Ehdr) || ph_end > size)
        return 0;

    const Elf32_Phdr* ph = (const Elf32_Phdr*)(data + h->e_phoff);
    int has_load = 0;
    int entry_executable = 0;
    int tls_seen = 0;

    for (uint32_t i = 0; i < h->e_phnum; ++i) {
        const Elf32_Phdr* p = &ph[i];

        if (p->p_type == PT_LOAD || p->p_type == ELF_PT_TLS) {
            if (p->p_type == ELF_PT_TLS && ++tls_seen > 1) return 0;
            uint64_t file_end = (uint64_t)p->p_offset + p->p_filesz;
            uint64_t mem_end = (uint64_t)p->p_vaddr + p->p_memsz;
            if (p->p_filesz > p->p_memsz || file_end > size ||
                mem_end > ELF_USER_LIMIT || mem_end > 0xFFFFFFFFULL)
                return 0;

            if (p->p_type == PT_LOAD && p->p_memsz) {
                /* Keep the fixed user stack and loader-reserved top region
                 * clear of executable segments. */
                if (p->p_vaddr < 0x1000u ||
                    (p->p_vaddr < ELF_USER_LIMIT &&
                     mem_end > ELF_STACK_BASE))
                    return 0;
                if (p->p_align > 1u &&
                    ((p->p_align & (p->p_align - 1u)) != 0u ||
                     ((p->p_vaddr - p->p_offset) & (p->p_align - 1u)) != 0u))
                    return 0;
                has_load = 1;
                if ((p->p_flags & ELF_PF_X) &&
                    h->e_entry >= p->p_vaddr &&
                    (uint64_t)h->e_entry < mem_end)
                    entry_executable = 1;
            }
        } else if (p->p_type == PT_DYNAMIC) {
            /* Dynamic linking is not yet supported by this kernel. The
             * previous resolver dereferenced dynamic pointers, symbol indices,
             * string offsets and relocation targets without proving that each
             * range belonged to a mapped PT_LOAD segment. Reject these images
             * rather than execute an incompletely validated loader path.
             * Static ET_EXEC images remain supported. */
            return 0;
        }
    }

    if (!has_load || !entry_executable) return 0;
    if (out_header) *out_header = h;
    if (out_phdrs) *out_phdrs = ph;
    return 1;
}


#define ELF_PF_W 2u

static int elf_page_needs_write(const Elf32_Phdr* phdrs, uint32_t count,
                                uint32_t page) {
    uint64_t page_end = (uint64_t)page + 4096u;
    for (uint32_t i = 0; i < count; ++i) {
        const Elf32_Phdr* p = &phdrs[i];
        if (p->p_type != PT_LOAD || !(p->p_flags & ELF_PF_W) ||
            !p->p_memsz) continue;
        uint64_t seg_end = (uint64_t)p->p_vaddr + p->p_memsz;
        if ((uint64_t)p->p_vaddr < page_end && seg_end > page)
            return 1;
    }
    return 0;
}

static int elf_apply_segment_permissions(const Elf32_Phdr* phdrs,
                                         uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        const Elf32_Phdr* p = &phdrs[i];
        if (p->p_type != PT_LOAD || !p->p_memsz) continue;
        uint32_t start = p->p_vaddr & ~0xFFFu;
        uint32_t end = (uint32_t)(((uint64_t)p->p_vaddr +
                                   p->p_memsz + 0xFFFu) & ~0xFFFULL);
        for (uint32_t page = start; page < end; page += 4096u) {
            int writable = elf_page_needs_write(phdrs, count, page);
            if (!paging_set_user_page_writable(page, writable))
                return 0;
        }
    }
    return 1;
}

#define ELF_TLS_BASE 0xD0000000u
#define ELF_TLS_LIMIT 0xD1000000u

static int elf_load_tls(const Elf32_Phdr* phdrs, uint32_t count,
                        const uint8_t* data, size_t file_size,
                        uint32_t* out_tls_base) {
    if (!out_tls_base) return 0;
    *out_tls_base = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const Elf32_Phdr* p = &phdrs[i];
        if (p->p_type != ELF_PT_TLS) continue;
        if (p->p_memsz > ELF_TLS_LIMIT - ELF_TLS_BASE ||
            p->p_filesz > p->p_memsz ||
            (uint64_t)p->p_offset + p->p_filesz > file_size)
            return 0;

        uint64_t end = (uint64_t)ELF_TLS_BASE + p->p_memsz;
        uint32_t map_end = (uint32_t)((end + 0xFFFu) & ~0xFFFULL);
        for (uint32_t page = ELF_TLS_BASE; page < map_end; page += 4096u) {
            if (!elf_map_zero_page(page)) return 0;
        }
        if (p->p_filesz)
            memcpy((void*)(uintptr_t)ELF_TLS_BASE, data + p->p_offset,
                   p->p_filesz);
        *out_tls_base = ELF_TLS_BASE;
    }
    return 1;
}


/* Build argc/argv on the mapped 8 KiB user stack. All writes are bounded by
 * the stack mapping; malformed or oversized arguments fail without changing
 * the task's active address space. */
static int elf_build_initial_stack(uint32_t stack_top, const char* filename,
                                   const char* args_str, uint32_t* out_sp) {
    if (!filename || !out_sp || stack_top < 8192u) return 0;
    const uint32_t stack_bottom = stack_top - 8192u;
    uint32_t sp = stack_top;
    uint32_t argv[32];
    int argc = 0;

    size_t filename_len = strlen(filename) + 1u;
    if (filename_len > sp - stack_bottom) return 0;
    sp -= (uint32_t)filename_len;
    memcpy((void*)(uintptr_t)sp, filename, filename_len);
    argv[argc++] = sp;

    if (args_str) {
        char buf[256];
        strncpy(buf, args_str, sizeof(buf) - 1u);
        buf[sizeof(buf) - 1u] = '\0';
        char* p = buf;
        while (*p && argc < 31) {
            while (*p == ' ') ++p;
            if (!*p) break;
            char* start = p;
            while (*p && *p != ' ') ++p;
            if (*p) *p++ = '\0';

            size_t arg_len = strlen(start) + 1u;
            if (arg_len > sp - stack_bottom) return 0;
            sp -= (uint32_t)arg_len;
            memcpy((void*)(uintptr_t)sp, start, arg_len);
            argv[argc++] = sp;
        }
    }

    argv[argc] = 0;
    sp &= ~3u;
    uint32_t argv_bytes = (uint32_t)(argc + 1) * sizeof(uint32_t);
    if (argv_bytes > sp - stack_bottom) return 0;
    sp -= argv_bytes;
    uint32_t argv_ptr = sp;
    memcpy((void*)(uintptr_t)sp, argv, argv_bytes);

    if (sp - stack_bottom < 8u) return 0;
    sp -= 4u;
    *(uint32_t*)(uintptr_t)sp = argv_ptr;
    sp -= 4u;
    *(uint32_t*)(uintptr_t)sp = (uint32_t)argc;
    *out_sp = sp;
    return 1;
}


int elf_load_and_run(const char* filename, const char* args_str) {
    size_t file_size;
    const uint8_t* elf_data = (const uint8_t*)tar_get_file(filename, &file_size);
    
    if (!elf_data) {
        elf_boot_diag("initrd executable not found");
        terminal_printf("  [ELF] File not found: %s\n", filename);
        return -1;
    }
    
    const Elf32_Ehdr* validated_header = 0;
    const Elf32_Phdr* validated_phdrs = 0;
    if (!elf_validate_image(elf_data, file_size,
                            &validated_header, &validated_phdrs)) {
        elf_boot_diag("invalid or unsupported ELF image");
        terminal_printf("  [ELF] Invalid or unsupported ELF32 executable.\n");
        return -1;
    }
    const Elf32_Ehdr* header = validated_header;

    extern uint32_t* paging_get_current_dir();
    extern uint32_t* paging_create_user_directory(void);
    extern void paging_switch_directory(uint32_t* dir);
    
    uint32_t* old_dir = paging_get_current_dir();
    uint32_t* new_dir = paging_create_user_directory();
    if (!new_dir) {
        elf_boot_diag("unable to allocate user page directory");
        terminal_printf("  [ELF] Unable to allocate a clean user page directory.\n");
        return -1;
    }

    /* This loader temporarily runs with the user CR3 active so it can copy
     * segment bytes directly to their virtual addresses. A timer preemption
     * would let the scheduler restore the kernel CR3 for this kernel thread;
     * when the loader resumed it would write/map through the wrong directory.
     * Keep this short per-CPU critical section unpreemptible until kernel CR3
     * has been restored. Other CPUs remain free to run. */
    uint32_t irq_flags = elf_disable_local_preemption();
    paging_switch_directory(new_dir);
    
    const Elf32_Phdr* phdrs = validated_phdrs;
    
    for (int i = 0; i < header->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            uint32_t vaddr = phdrs[i].p_vaddr;
            uint32_t memsz = phdrs[i].p_memsz;
            uint32_t filesz = phdrs[i].p_filesz;
            uint32_t offset = phdrs[i].p_offset;
            uint32_t start_page = vaddr & ~0xFFF;
            uint32_t end_page = (vaddr + memsz + 0xFFF) & ~0xFFF;
            for (uint32_t page = start_page; page < end_page; page += 4096) {
                if (!elf_map_zero_page(page)) {
                    elf_boot_diag("unable to allocate/map ELF segment page");
                    terminal_printf("  [ELF] Unable to allocate or map segment page.\n");
                    elf_abort_user_load(old_dir, new_dir, irq_flags);
                    return -1;
                }
            }
            if (filesz > 0) {
                if (offset + filesz > file_size || filesz > memsz) {
                    elf_boot_diag("ELF segment bounds invalid");
                    terminal_printf("  [ELF] Segment bounds invalid.\n");
                    elf_abort_user_load(old_dir, new_dir, irq_flags);
                    return -1;
                }
                memcpy((void*)vaddr, elf_data + offset, filesz);
            }
        }
    }

    uint32_t tls_base = 0;
    if (!elf_load_tls(phdrs, header->e_phnum, elf_data, file_size,
                      &tls_base)) {
        elf_boot_diag("unable to load TLS segment");
        elf_abort_user_load(old_dir, new_dir, irq_flags);
        return -1;
    }

    // Allocate User Stack (8KB at 0xB0000000)
    uint32_t user_stack_top = 0xB0000000;
    for (uint32_t p = user_stack_top - 8192; p < user_stack_top; p += 4096) {
        if (!elf_map_zero_page(p)) {
            elf_boot_diag("unable to allocate/map user stack page");
            elf_abort_user_load(old_dir, new_dir, irq_flags);
            return -1;
        } // User, R/W
    }

    if (!elf_apply_segment_permissions(validated_phdrs, header->e_phnum)) {
        elf_boot_diag("unable to set ELF segment permissions");
        elf_abort_user_load(old_dir, new_dir, irq_flags);
        terminal_printf("  [ELF] Unable to apply segment permissions.\n");
        return -1;
    }

    uint32_t initial_sp = 0;
    if (!elf_build_initial_stack(user_stack_top, filename, args_str,
                                 &initial_sp)) {
        elf_boot_diag("unable to build initial user stack");
        elf_abort_user_load(old_dir, new_dir, irq_flags);
        terminal_printf("  [ELF] Arguments exceed the user stack.\n");
        return -1;
    }
    user_stack_top = initial_sp;

    // Switch back to kernel directory so we don't crash before schedule
    paging_switch_directory(old_dir);

    extern int task_create_user_with_tls(const char* name, uint32_t entry,
                                         uint32_t user_stack_top,
                                         uint32_t* page_directory,
                                         uint32_t tls_base);
    int pid = task_create_user_with_tls(filename, header->e_entry,
                                        user_stack_top, new_dir, tls_base);
    if (pid < 0) {
        elf_boot_diag("unable to create user task");
        paging_destroy_directory(new_dir);
        elf_restore_local_preemption(irq_flags);
        terminal_printf("  [ELF] Unable to create user task.\n");
        return -1;
    }
    elf_restore_local_preemption(irq_flags);
    terminal_printf("  [ELF] Spawning Ring 3 Task for %s (PID %d)...\n", filename, pid);
    return pid;
}

int task_exec(const char* filename, const char* args_str, struct registers* regs) {
    if (!regs) return -1;
    size_t file_size;
    const uint8_t* elf_data = (const uint8_t*)tar_get_file(filename, &file_size);
    if (!elf_data) return -1;
    
    const Elf32_Ehdr* header = 0;
    const Elf32_Phdr* validated_phdrs = 0;
    if (!elf_validate_image(elf_data, file_size,
                            &header, &validated_phdrs))
        return -1;

    extern uint32_t* paging_get_current_dir();
    extern uint32_t* paging_clone_directory(void);
    extern void paging_switch_directory(uint32_t* dir);
    
    uint32_t* old_dir = paging_get_current_dir();
    uint32_t* new_dir = paging_create_user_directory();
    if (!new_dir) return -1;
    paging_switch_directory(new_dir);
    
    const Elf32_Phdr* phdrs = validated_phdrs;
    for (int i = 0; i < header->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            uint32_t vaddr = phdrs[i].p_vaddr;
            uint32_t memsz = phdrs[i].p_memsz;
            uint32_t filesz = phdrs[i].p_filesz;
            uint32_t offset = phdrs[i].p_offset;
            
            uint32_t start_page = vaddr & ~0xFFF;
            uint32_t end_page = (vaddr + memsz + 0xFFF) & ~0xFFF;
            for (uint32_t page = start_page; page < end_page; page += 4096) {
                if (!elf_map_zero_page(page)) {
                    paging_switch_directory(old_dir);
                    paging_destroy_directory(new_dir);
                    return -1;
                }
            }
            if (filesz > 0 && offset + filesz <= file_size && filesz <= memsz)
                memcpy((void*)vaddr, elf_data + offset, filesz);
        }
    }

    uint32_t tls_base = 0;
    if (!elf_load_tls(phdrs, header->e_phnum, elf_data, file_size,
                      &tls_base)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        return -1;
    }

    uint32_t user_stack_top = 0xB0000000;
    for (uint32_t p = user_stack_top - 8192; p < user_stack_top; p += 4096) {
        if (!elf_map_zero_page(p)) {
            paging_switch_directory(old_dir);
            paging_destroy_directory(new_dir);
            return -1;
        }
    }

    if (!elf_apply_segment_permissions(validated_phdrs, header->e_phnum)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        return -1;
    }

    uint32_t initial_sp = 0;
    if (!elf_build_initial_stack(user_stack_top, filename, args_str,
                                 &initial_sp)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        return -1;
    }

    task_t* cur = task_current();
    if (!cur) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        return -1;
    }
    cur->page_directory = new_dir;
    cur->tls_base = tls_base;
    paging_switch_directory(new_dir);
    if (old_dir != new_dir && old_dir != kernel_page_directory)
        paging_destroy_directory(old_dir);

    // Modify the registers pushed by the interrupt handler
    regs->eip = header->e_entry;
    regs->useresp = initial_sp;
    
    return 0;
}
