#include "elf.h"
#include "tar.h"
#include "paging.h"
#include "pmm.h"
#include "string.h"
#include "kernel.h"
#include "task.h"

extern uint32_t* kernel_page_directory;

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
    int dynamic_seen = 0;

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
            uint64_t dyn_end = (uint64_t)p->p_offset + p->p_filesz;
            if (++dynamic_seen > 1 || dyn_end > size ||
                p->p_filesz < sizeof(Elf32_Dyn) ||
                (p->p_filesz % sizeof(Elf32_Dyn)) != 0u)
                return 0;

            /* The runtime resolver walks dynamic entries until DT_NULL.
             * Require a terminator inside the validated file-backed range. */
            const Elf32_Dyn* entries =
                (const Elf32_Dyn*)(data + p->p_offset);
            uint32_t entry_count = p->p_filesz / sizeof(Elf32_Dyn);
            int terminated = 0;
            for (uint32_t j = 0; j < entry_count; ++j) {
                if (entries[j].d_tag == DT_NULL) {
                    terminated = 1;
                    break;
                }
            }
            if (!terminated) return 0;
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


// ─── Dynamic Linking Helpers ───────────────────────────────────────────────────
static void load_shared_library(const char* libname, uint32_t load_base) {
    size_t sz;
    const uint8_t* lib_data = (const uint8_t*)tar_get_file(libname, &sz);
    if (!lib_data) return;
    Elf32_Ehdr* hdr = (Elf32_Ehdr*)lib_data;
    if (hdr->e_ident_mag != ELF_MAGIC) return;
    Elf32_Phdr* phdrs = (Elf32_Phdr*)(lib_data + hdr->e_phoff);
    for (int i=0; i<hdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            uint32_t vaddr = phdrs[i].p_vaddr + load_base;
            uint32_t memsz = phdrs[i].p_memsz;
            uint32_t filesz = phdrs[i].p_filesz;
            uint32_t offset = phdrs[i].p_offset;
            uint32_t start_page = vaddr & ~0xFFF;
            uint32_t end_page = (vaddr + memsz + 0xFFF) & ~0xFFF;
            for (uint32_t page = start_page; page < end_page; page += 4096) {
                if (!elf_map_zero_page(page))
                    return;
            }
            if (filesz > 0 && offset + filesz <= sz && filesz <= memsz)
                memcpy((void*)vaddr, lib_data + offset, filesz);
        }
    }

    /* Apply relocations to the library's own PLT GOT entries.
     * Since this is a shared object loaded at load_base (not 0),
     * all PLT stub addresses stored in .got.plt need +load_base. */
    Elf32_Dyn* dyn = 0;
    for (int i=0; i<hdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_DYNAMIC) {
            dyn = (Elf32_Dyn*)(lib_data + phdrs[i].p_offset);
            break;
        }
    }
    if (!dyn) return;

    uint32_t jmprel_off = 0, pltrelsz = 0;
    uint32_t pltgot_va = 0;
    for (Elf32_Dyn* d = dyn; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_JMPREL)   jmprel_off = d->d_un.d_ptr;  /* file-relative VA */
        if (d->d_tag == DT_PLTRELSZ) pltrelsz   = d->d_un.d_val;
        if (d->d_tag == DT_PLTGOT)   pltgot_va  = d->d_un.d_ptr;  /* file-relative VA */
    }

    /* Patch .got.plt: GOT[0] = .dynamic VA+base, GOT[1]=0, GOT[2]=0,
     * GOT[3..] = initial PLT stub addresses (file-relative) + load_base */
    if (pltgot_va) {
        uint32_t* got = (uint32_t*)(load_base + pltgot_va);
        got[0] = load_base + got[0]; /* .dynamic VA */
        got[1] = 0;                   /* link_map (unused) */
        got[2] = 0;                   /* dl_resolve (unused) */
        /* Patch each PLT entry's initial GOT stub pointer */
        int count = (int)(pltrelsz / 8); /* each Elf32_Rel = 8 bytes */
        for (int i = 0; i < count; i++) {
            got[3 + i] = load_base + got[3 + i]; /* relocate stub addr */
        }
    }

    /* Now resolve the library's own PLT entries against itself (self-contained). */
    if (!jmprel_off || !pltrelsz) return;
    Elf32_Rel* rels = (Elf32_Rel*)(lib_data + jmprel_off);
    int count = (int)(pltrelsz / sizeof(Elf32_Rel));

    /* Build symtab/strtab pointers from the dynamic section */
    uint32_t symtab_off = 0, strtab_off = 0;
    for (Elf32_Dyn* d = dyn; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_SYMTAB) symtab_off = d->d_un.d_ptr;
        if (d->d_tag == DT_STRTAB) strtab_off = d->d_un.d_ptr;
    }
    if (!symtab_off || !strtab_off) return;

    Elf32_Sym* symtab = (Elf32_Sym*)(lib_data + symtab_off);
    const char* strtab = (const char*)(lib_data + strtab_off);

    for (int i = 0; i < count; i++) {
        uint32_t sym_idx = ELF32_R_SYM(rels[i].r_info);
        uint32_t sym_val = symtab[sym_idx].st_value;
        if (sym_val) {
            /* Symbol is defined within the library — patch to load_base + sym_val */
            uint32_t* target = (uint32_t*)(load_base + rels[i].r_offset);
            *target = load_base + sym_val;
            (void)strtab; /* strtab available for debugging if needed */
        }
    }
}

static uint32_t find_sym_in_lib(const char* libname, const char* sym_name, uint32_t load_base) {
    size_t sz;
    const uint8_t* lib_data = (const uint8_t*)tar_get_file(libname, &sz);
    if (!lib_data) return 0;
    Elf32_Ehdr* hdr = (Elf32_Ehdr*)lib_data;
    Elf32_Phdr* phdrs = (Elf32_Phdr*)(lib_data + hdr->e_phoff);
    Elf32_Dyn* dyn = 0;
    for (int i=0; i<hdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_DYNAMIC) {
            dyn = (Elf32_Dyn*)(lib_data + phdrs[i].p_offset);
            break;
        }
    }
    if (!dyn) return 0;
    Elf32_Sym* symtab = 0;
    const char* strtab = 0;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        if (dyn->d_tag == DT_SYMTAB) symtab = (Elf32_Sym*)(lib_data + dyn->d_un.d_ptr);
        if (dyn->d_tag == DT_STRTAB) strtab = (const char*)(lib_data + dyn->d_un.d_ptr);
    }
    if (!symtab || !strtab) return 0;
    for (int i=1; i<500; i++) { // Simple bounded linear search
        if (symtab[i].st_name) {
            if (strcmp(strtab + symtab[i].st_name, sym_name) == 0) {
                return load_base + symtab[i].st_value;
            }
        }
    }
    return 0;
}

static void resolve_dynamic_links(const uint8_t* elf_data) {
    extern void com1_print(const char*);
    extern void com1_print_hex(uint32_t);

    Elf32_Ehdr* hdr = (Elf32_Ehdr*)elf_data;
    Elf32_Phdr* phdrs = (Elf32_Phdr*)(elf_data + hdr->e_phoff);
    Elf32_Dyn* dyn = 0;
    for (int i=0; i<hdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_DYNAMIC) {
            // For non-PIE executable, p_offset points to the data in the file
            dyn = (Elf32_Dyn*)(elf_data + phdrs[i].p_offset);
            break;
        }
    }
    if (!dyn) return;

    // We found a dynamic section! Let's load our shared library.
    uint32_t libc_base = 0x20000000;
    load_shared_library("libc.so", libc_base);
    com1_print("[ELF] libc.so loaded at 0x20000000\n");

    Elf32_Sym* symtab = 0;
    const char* strtab = 0;
    Elf32_Rel* jmprel = 0;
    uint32_t pltrelsz = 0;

    for (; dyn->d_tag != DT_NULL; dyn++) {
        // Since we already mapped the executable into memory, d_ptr is a virtual address
        if (dyn->d_tag == DT_SYMTAB) symtab = (Elf32_Sym*)dyn->d_un.d_ptr;
        if (dyn->d_tag == DT_STRTAB) strtab = (const char*)dyn->d_un.d_ptr;
        if (dyn->d_tag == DT_JMPREL) jmprel = (Elf32_Rel*)dyn->d_un.d_ptr;
        if (dyn->d_tag == DT_PLTRELSZ) pltrelsz = dyn->d_un.d_val;
    }

    com1_print("[ELF] symtab="); com1_print_hex((uint32_t)symtab);
    com1_print(" strtab="); com1_print_hex((uint32_t)strtab);
    com1_print(" jmprel="); com1_print_hex((uint32_t)jmprel);
    com1_print(" pltrelsz="); com1_print_hex(pltrelsz); com1_print("\n");

    if (jmprel && symtab && strtab) {
        int count = pltrelsz / sizeof(Elf32_Rel);
        for (int i=0; i<count; i++) {
            uint32_t sym_idx = ELF32_R_SYM(jmprel[i].r_info);
            const char* name = strtab + symtab[sym_idx].st_name;
            uint32_t addr = find_sym_in_lib("libc.so", name, libc_base);
            com1_print("[ELF] PLT["); com1_print_hex(i);
            com1_print("] offset="); com1_print_hex(jmprel[i].r_offset);
            com1_print(" sym="); com1_print(name ? name : "?");
            com1_print(" -> "); com1_print_hex(addr); com1_print("\n");
            if (addr) {
                uint32_t* target = (uint32_t*)jmprel[i].r_offset; // Virtual address
                *target = addr;
            }
        }
    }
}


int elf_load_and_run(const char* filename, const char* args_str) {
    size_t file_size;
    const uint8_t* elf_data = (const uint8_t*)tar_get_file(filename, &file_size);
    
    if (!elf_data) {
        terminal_printf("  [ELF] File not found: %s\n", filename);
        return -1;
    }
    
    const Elf32_Ehdr* validated_header = 0;
    const Elf32_Phdr* validated_phdrs = 0;
    if (!elf_validate_image(elf_data, file_size,
                            &validated_header, &validated_phdrs)) {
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
        terminal_printf("  [ELF] Unable to allocate a clean user page directory.\n");
        return -1;
    }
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
                    terminal_printf("  [ELF] Unable to allocate or map segment page.\n");
                    paging_switch_directory(old_dir);
                    paging_destroy_directory(new_dir);
                    return -1;
                }
            }
            if (filesz > 0) {
                if (offset + filesz > file_size || filesz > memsz) {
                    terminal_printf("  [ELF] Segment bounds invalid.\n");
                    paging_switch_directory(old_dir);
                    paging_destroy_directory(new_dir);
                    return -1;
                }
                memcpy((void*)vaddr, elf_data + offset, filesz);
            }
        }
    }

    uint32_t tls_base = 0;
    if (!elf_load_tls(phdrs, header->e_phnum, elf_data, file_size,
                      &tls_base)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        return -1;
    }

    // Allocate User Stack (8KB at 0xB0000000)
    uint32_t user_stack_top = 0xB0000000;
    for (uint32_t p = user_stack_top - 8192; p < user_stack_top; p += 4096) {
        if (!elf_map_zero_page(p)) {
            paging_switch_directory(old_dir);
            paging_destroy_directory(new_dir);
            return -1;
        } // User, R/W
    }

    // Resolve dynamic links while loader mappings are still writable.
    resolve_dynamic_links(elf_data);
    if (!elf_apply_segment_permissions(validated_phdrs, header->e_phnum)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
        terminal_printf("  [ELF] Unable to apply segment permissions.\n");
        return -1;
    }

    uint32_t initial_sp = 0;
    if (!elf_build_initial_stack(user_stack_top, filename, args_str,
                                 &initial_sp)) {
        paging_switch_directory(old_dir);
        paging_destroy_directory(new_dir);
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
        paging_destroy_directory(new_dir);
        terminal_printf("  [ELF] Unable to create user task.\n");
        return -1;
    }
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

    // Resolve dynamic links while loader mappings are still writable.
    resolve_dynamic_links(elf_data);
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
