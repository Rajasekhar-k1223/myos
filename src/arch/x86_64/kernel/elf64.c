#include "elf64.h"
#include "arch/x86_64/memory/pmm64.h"
#include "arch/x86_64/memory/vmm64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"
#include "shared/vfs/vfs.h"

#define USER_STACK_BASE 0x00007FFFF0000000ULL
#define USER_STACK_PAGES 16ULL
#define USER_STACK_TOP  (USER_STACK_BASE + (USER_STACK_PAGES * 4096ULL) - 16ULL)

int elf64_validate(const void* buf, size_t size) {
    if (!buf) return ELF64_ERR_NULL;
    if (size < sizeof(Elf64_Ehdr)) return ELF64_ERR_TRUNC;

    const Elf64_Ehdr* ehdr = (const Elf64_Ehdr*)buf;

    /* Magic check "\x7FELF" */
    if (*(const uint32_t*)ehdr->e_ident != ELF_MAGIC) {
        return ELF64_ERR_MAGIC;
    }

    /* Class check: must be ELFCLASS64 */
    if (ehdr->e_ident[4] != ELFCLASS64) {
        return ELF64_ERR_CLASS;
    }

    /* Little-endian */
    if (ehdr->e_ident[5] != ELFDATA2LSB) {
        return ELF64_ERR_CLASS;
    }

    /* Version */
    if (ehdr->e_ident[6] != EV_CURRENT) {
        return ELF64_ERR_CLASS;
    }

    /* Architecture: x86-64 */
    if (ehdr->e_machine != EM_X86_64) {
        return ELF64_ERR_MACHINE;
    }

    /* Type: Static Executable ET_EXEC only (dynamic linking unsupported) */
    if (ehdr->e_type != ET_EXEC) {
        return ELF64_ERR_TYPE;
    }

    /* Header sizing */
    if (ehdr->e_ehsize < sizeof(Elf64_Ehdr) || ehdr->e_phentsize < sizeof(Elf64_Phdr) || ehdr->e_phentsize > 1024) {
        return ELF64_ERR_TRUNC;
    }

    /* Program header table bounds check */
    if (ehdr->e_phnum == 0 || ehdr->e_phnum > 64) return ELF64_ERR_BOUNDS;
    uint64_t ph_table_bytes = (uint64_t)ehdr->e_phnum * (uint64_t)ehdr->e_phentsize;
    if (ehdr->e_phoff + ph_table_bytes < ehdr->e_phoff) return ELF64_ERR_BOUNDS;
    if (ehdr->e_phoff + ph_table_bytes > size) return ELF64_ERR_BOUNDS;

    /* Validate Program Headers */
    bool has_executable_segment = false;
    bool entry_in_segment = false;
    uint32_t load_count = 0;
    uint64_t load_starts[16];
    uint64_t load_ends[16];

    for (uint16_t i = 0; i < ehdr->e_phnum; i++) {
        const Elf64_Phdr* phdr = (const Elf64_Phdr*)((const uint8_t*)buf + ehdr->e_phoff + (i * ehdr->e_phentsize));

        /* Reject dynamic linking, interp, or relocations */
        if (phdr->p_type == PT_DYNAMIC || phdr->p_type == PT_INTERP) {
            return ELF64_ERR_TYPE;
        }

        if (phdr->p_type != PT_LOAD) continue;

        /* W^X Enforcement: Reject segments that are both writable and executable */
        if ((phdr->p_flags & PF_W) && (phdr->p_flags & PF_X)) {
            return ELF64_ERR_WX;
        }

        /* File bounds */
        if (phdr->p_offset + phdr->p_filesz < phdr->p_offset) return ELF64_ERR_BOUNDS;
        if (phdr->p_offset + phdr->p_filesz > size) return ELF64_ERR_BOUNDS;

        /* Memory size must be >= file size */
        if (phdr->p_memsz < phdr->p_filesz) return ELF64_ERR_SEGMENT;

        /* Address range validation: must be user-space (< 0x00007FFFF0000000) and not in null page */
        if (phdr->p_vaddr < 0x0000000000200000ULL) return ELF64_ERR_SEGMENT;
        if (phdr->p_vaddr + phdr->p_memsz < phdr->p_vaddr) return ELF64_ERR_SEGMENT;
        if (phdr->p_vaddr + phdr->p_memsz > 0x00007FFFF0000000ULL) return ELF64_ERR_SEGMENT;

        /* Alignment check */
        if (phdr->p_align > 1) {
            if ((phdr->p_vaddr % phdr->p_align) != (phdr->p_offset % phdr->p_align)) {
                return ELF64_ERR_SEGMENT;
            }
        }

        /* Overlap check against previously seen PT_LOAD segments */
        uint64_t seg_start = phdr->p_vaddr;
        uint64_t seg_end = phdr->p_vaddr + phdr->p_memsz;
        for (uint32_t k = 0; k < load_count; k++) {
            if (seg_start < load_ends[k] && seg_end > load_starts[k]) {
                return ELF64_ERR_OVERLAP;
            }
        }
        if (load_count < 16) {
            load_starts[load_count] = seg_start;
            load_ends[load_count] = seg_end;
            load_count++;
        }

        if (phdr->p_flags & PF_X) {
            has_executable_segment = true;
            /* Entry point must be strictly inside initialized file data of an executable segment */
            if (ehdr->e_entry >= phdr->p_vaddr && ehdr->e_entry < phdr->p_vaddr + phdr->p_filesz) {
                entry_in_segment = true;
            }
        }
    }

    if (!has_executable_segment || !entry_in_segment) {
        return ELF64_ERR_ENTRY;
    }

    return ELF64_OK;
}

int elf64_load(const void* buf, size_t size, uint64_t* pml4, uint64_t* out_entry, uint64_t* out_stack_top) {
    int val_err = elf64_validate(buf, size);
    if (val_err != ELF64_OK) return val_err;

    const Elf64_Ehdr* ehdr = (const Elf64_Ehdr*)buf;

    /* Ensure guard page directly below stack is unmapped */
    vmm64_unmap_page_in(pml4, USER_STACK_BASE - 4096ULL);

    /* 1. Allocate and map User Stack */
    for (uint64_t p = 0; p < USER_STACK_PAGES; p++) {
        uint64_t vaddr = USER_STACK_BASE + (p * 4096ULL);
        uint64_t frame = pmm64_alloc_frame();
        if (!frame) return ELF64_ERR_NOMEM;
        memset((void*)frame, 0, 4096);
        bool ok = vmm64_map_page_in(pml4, vaddr, frame, VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_USER);
        if (!ok) return ELF64_ERR_NOMEM;
    }

    /* 2. Load PT_LOAD segments */
    for (uint16_t i = 0; i < ehdr->e_phnum; i++) {
        const Elf64_Phdr* phdr = (const Elf64_Phdr*)((const uint8_t*)buf + ehdr->e_phoff + (i * ehdr->e_phentsize));
        if (phdr->p_type != PT_LOAD) continue;

        uint64_t seg_start = phdr->p_vaddr;
        uint64_t seg_end   = phdr->p_vaddr + phdr->p_memsz;
        uint64_t page_start = seg_start & ~0xFFFULL;
        uint64_t page_end   = (seg_end + 4095) & ~0xFFFULL;

        uint64_t flags = VMM_FLAG_PRESENT | VMM_FLAG_USER;
        if (phdr->p_flags & PF_W) flags |= VMM_FLAG_WRITABLE;
        if (!(phdr->p_flags & PF_X)) flags |= VMM_FLAG_NO_EXECUTE;

        for (uint64_t vaddr = page_start; vaddr < page_end; vaddr += 4096ULL) {
            uint64_t frame = pmm64_alloc_frame();
            if (!frame) return ELF64_ERR_NOMEM;
            memset((void*)frame, 0, 4096);

            /* Map page */
            bool ok = vmm64_map_page_in(pml4, vaddr, frame, flags);
            if (!ok) return ELF64_ERR_NOMEM;

            /* Copy file content to frame */
            uint64_t page_v_start = vaddr;
            uint64_t page_v_end   = vaddr + 4096ULL;

            uint64_t file_v_start = phdr->p_vaddr;
            uint64_t file_v_end   = phdr->p_vaddr + phdr->p_filesz;

            uint64_t copy_start = (page_v_start > file_v_start) ? page_v_start : file_v_start;
            uint64_t copy_end   = (page_v_end < file_v_end) ? page_v_end : file_v_end;

            if (copy_end > copy_start) {
                size_t copy_len = copy_end - copy_start;
                size_t page_off = copy_start - page_v_start;
                size_t file_off = phdr->p_offset + (copy_start - file_v_start);

                memcpy((void*)(frame + page_off), (const uint8_t*)buf + file_off, copy_len);
            }
        }
    }

    if (out_entry) *out_entry = ehdr->e_entry;
    if (out_stack_top) *out_stack_top = USER_STACK_TOP;

    serial64_printf("[ELF64] Loaded binary: Entry=0x%x, StackTop=0x%x\n", ehdr->e_entry, USER_STACK_TOP);
    return ELF64_OK;
}

int elf64_load_from_vfs(const char* path, uint64_t* pml4, uint64_t* out_entry, uint64_t* out_stack_top) {
    if (!path) return ELF64_ERR_NULL;

    uint8_t* file_buf = NULL;
    size_t file_sz = 0;
    int err = vfs64_read_all(path, &file_buf, &file_sz);
    if (err != 0 || !file_buf || file_sz == 0) {
        serial64_print("[ELF64 ERR] Failed to read from VFS: ");
        serial64_print(path);
        serial64_print("\n");
        return ELF64_ERR_VFS;
    }

    int rc = elf64_load(file_buf, file_sz, pml4, out_entry, out_stack_top);
    vfs64_free_read_all(file_buf);
    return rc;
}

