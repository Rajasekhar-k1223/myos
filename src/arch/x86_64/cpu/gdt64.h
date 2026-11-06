#ifndef ELSEA_X86_64_GDT64_H
#define ELSEA_X86_64_GDT64_H

#include <stdint.h>

#define GDT64_KERNEL_CODE  0x08
#define GDT64_KERNEL_DATA  0x10
#define GDT64_USER_CODE    0x18
#define GDT64_USER_DATA    0x20
#define GDT64_TSS          0x28

typedef struct {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;
} __attribute__((packed)) tss64_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) gdt64_ptr_t;

void gdt64_init(void);
void gdt64_set_kernel_stack(uint64_t rsp0);

#endif /* ELSEA_X86_64_GDT64_H */

