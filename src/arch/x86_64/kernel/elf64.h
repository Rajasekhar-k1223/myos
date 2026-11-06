#ifndef ELSEA_X86_64_ELF64_H
#define ELSEA_X86_64_ELF64_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define ELF_MAGIC 0x464C457FU  /* "\x7FELF" */

#define EI_NIDENT     16
#define ELFCLASS32    1
#define ELFCLASS64    2
#define ELFDATA2LSB   1
#define EV_CURRENT    1
#define EM_X86_64     62      /* 0x3E */
#define ET_EXEC       2
#define ET_DYN        3

#define PT_NULL       0
#define PT_LOAD       1
#define PT_DYNAMIC    2
#define PT_INTERP     3
#define PT_NOTE       4
#define PT_SHLIB      5
#define PT_PHDR       6
#define PT_TLS        7
#define PT_GNU_STACK  0x6474E551

#define PF_X          (1 << 0)
#define PF_W          (1 << 1)
#define PF_R          (1 << 2)

/* Error Codes */
#define ELF64_OK            0
#define ELF64_ERR_NULL     -1
#define ELF64_ERR_TRUNC    -2
#define ELF64_ERR_MAGIC    -3
#define ELF64_ERR_CLASS    -4
#define ELF64_ERR_MACHINE  -5
#define ELF64_ERR_TYPE     -6
#define ELF64_ERR_BOUNDS   -7
#define ELF64_ERR_SEGMENT  -8
#define ELF64_ERR_ENTRY    -9
#define ELF64_ERR_NOMEM    -10
#define ELF64_ERR_VFS      -11
#define ELF64_ERR_WX       -12
#define ELF64_ERR_OVERLAP  -13

typedef struct {
    uint8_t   e_ident[EI_NIDENT];
    uint16_t  e_type;
    uint16_t  e_machine;
    uint32_t  e_version;
    uint64_t  e_entry;
    uint64_t  e_phoff;
    uint64_t  e_shoff;
    uint32_t  e_flags;
    uint16_t  e_ehsize;
    uint16_t  e_phentsize;
    uint16_t  e_phnum;
    uint16_t  e_shentsize;
    uint16_t  e_shnum;
    uint16_t  e_shstrndx;
} __attribute__((packed)) Elf64_Ehdr;

typedef struct {
    uint32_t  p_type;
    uint32_t  p_flags;
    uint64_t  p_offset;
    uint64_t  p_vaddr;
    uint64_t  p_paddr;
    uint64_t  p_filesz;
    uint64_t  p_memsz;
    uint64_t  p_align;
} __attribute__((packed)) Elf64_Phdr;

/* Validates ELF64 header and program header table without loading */
int elf64_validate(const void* buf, size_t size);

/* Loads static ELF64 binary into target PML4 address space */
int elf64_load(const void* buf, size_t size, uint64_t* pml4, uint64_t* out_entry, uint64_t* out_stack_top);

/* Reads binary from VFS and loads into target PML4 */
int elf64_load_from_vfs(const char* path, uint64_t* pml4, uint64_t* out_entry, uint64_t* out_stack_top);

#endif /* ELSEA_X86_64_ELF64_H */
