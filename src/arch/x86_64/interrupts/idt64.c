#include "idt64.h"
#include "../cpu/gdt64.h"
#include <string.h>

#define IDT_MAX_ENTRIES 256

static idt64_entry_t g_idt[IDT_MAX_ENTRIES];
static idt64_ptr_t   g_idtr;

extern void* isr_stub_table[IDT_MAX_ENTRIES];

void idt64_set_gate(int num, uint64_t handler, uint16_t selector, uint8_t ist, uint8_t flags) {
    if (num < 0 || num >= IDT_MAX_ENTRIES) return;
    g_idt[num].offset_low  = (uint16_t)(handler & 0xFFFF);
    g_idt[num].selector    = selector;
    g_idt[num].ist         = ist & 0x07;
    g_idt[num].type_attr   = flags;
    g_idt[num].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    g_idt[num].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    g_idt[num].reserved    = 0;
}

void idt64_init(void) {
    memset(g_idt, 0, sizeof(g_idt));

    /* Register all 256 interrupt vectors */
    for (int i = 0; i < IDT_MAX_ENTRIES; i++) {
        uint8_t ist   = (i == 8) ? 1 : 0;       /* Vector 8 (Double Fault) uses IST1 stack */
        uint8_t flags = (i == 128) ? 0xEE : 0x8E; /* Vector 128 has DPL 3 for Ring 3 syscalls */
        idt64_set_gate(i, (uint64_t)isr_stub_table[i], GDT64_KERNEL_CODE, ist, flags);
    }

    /* Load IDTR */
    g_idtr.limit = sizeof(g_idt) - 1;
    g_idtr.base  = (uint64_t)g_idt;

    __asm__ volatile ("lidt %0" : : "m"(g_idtr));
}
