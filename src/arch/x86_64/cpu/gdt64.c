#include "gdt64.h"
#include <string.h>

/* GDT entry structure for standard 8-byte descriptors */
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed)) gdt_entry_t;

/* System segment descriptor for 16-byte TSS descriptor in 64-bit mode */
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
    uint32_t base_upper;
    uint32_t reserved;
} __attribute__((packed)) gdt_tss_entry_t;

static uint64_t g_gdt_table[8]; /* 8 x 8-byte slots: Null, KCode, KData, UCode, UData, TSS_low, TSS_high, Null */
static tss64_t  g_tss64;
static uint8_t  g_df_ist_stack[8192]; /* 8 KiB Double Fault IST stack */

static void gdt_set_entry(int index, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt_entry_t* entry = (gdt_entry_t*)&g_gdt_table[index];
    entry->base_low    = (base & 0xFFFF);
    entry->base_mid    = (base >> 16) & 0xFF;
    entry->base_high   = (base >> 24) & 0xFF;
    entry->limit_low   = (limit & 0xFFFF);
    entry->granularity = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    entry->access      = access;
}

static void gdt_set_tss(int index, uint64_t base, uint32_t limit) {
    gdt_tss_entry_t* tss_desc = (gdt_tss_entry_t*)&g_gdt_table[index];
    tss_desc->base_low    = (uint16_t)(base & 0xFFFF);
    tss_desc->base_mid    = (uint8_t)((base >> 16) & 0xFF);
    tss_desc->base_high   = (uint8_t)((base >> 24) & 0xFF);
    tss_desc->base_upper  = (uint32_t)((base >> 32) & 0xFFFFFFFF);
    tss_desc->limit_low   = (uint16_t)(limit & 0xFFFF);
    tss_desc->granularity = (uint8_t)((limit >> 16) & 0x0F);
    tss_desc->access      = 0x89; /* Present, DPL 0, 64-bit TSS Available */
    tss_desc->reserved    = 0;
}

void gdt64_set_kernel_stack(uint64_t rsp0) {
    g_tss64.rsp0 = rsp0;
}

void gdt64_init(void) {
    memset(g_gdt_table, 0, sizeof(g_gdt_table));
    memset(&g_tss64, 0, sizeof(g_tss64));

    /* Entry 0: Null Descriptor */
    g_gdt_table[0] = 0;

    /* Entry 1 (0x08): 64-bit Kernel Code (L=1, D=0, Access=0x9A, Gran=0x20) */
    gdt_set_entry(1, 0, 0xFFFFF, 0x9A, 0x20);

    /* Entry 2 (0x10): 64-bit Kernel Data (Access=0x92, Gran=0x00) */
    gdt_set_entry(2, 0, 0xFFFFF, 0x92, 0x00);

    /* Entry 3 (0x18): 64-bit User Code (L=1, D=0, Access=0xFA, Gran=0x20) */
    gdt_set_entry(3, 0, 0xFFFFF, 0xFA, 0x20);

    /* Entry 4 (0x20): 64-bit User Data (Access=0xF2, Gran=0x00) */
    gdt_set_entry(4, 0, 0xFFFFF, 0xF2, 0x00);

    /* Set up TSS IST1 for Double Fault */
    g_tss64.ist1 = (uint64_t)g_df_ist_stack + sizeof(g_df_ist_stack);
    g_tss64.iopb_offset = sizeof(g_tss64);

    /* Entry 5 & 6 (0x28): 64-bit TSS (spans 16 bytes) */
    gdt_set_tss(5, (uint64_t)&g_tss64, sizeof(tss64_t) - 1);

    /* Load GDTR */
    gdt64_ptr_t gdt_ptr;
    gdt_ptr.limit = sizeof(g_gdt_table) - 1;
    gdt_ptr.base  = (uint64_t)g_gdt_table;

    __asm__ volatile ("lgdt %0" : : "m"(gdt_ptr));

    /* Reload segment registers */
    __asm__ volatile (
        "pushq $0x08\n"
        "lea 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%ss\n"
        "mov $0, %%ax\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        : : : "rax", "memory"
    );

    /* Load Task Register (LTR) with TSS selector 0x28 */
    __asm__ volatile ("ltr %%ax" : : "a"((uint16_t)GDT64_TSS));
}

