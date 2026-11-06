#include "idt64.h"
#include "../cpu/gdt64.h"
#include <string.h>

#define IDT_MAX_ENTRIES 256

static idt64_entry_t g_idt[IDT_MAX_ENTRIES];
static idt64_ptr_t   g_idtr;

/* Declarations of assembly ISR stubs */
extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);
extern void isr32(void); extern void isr33(void); extern void isr34(void); extern void isr35(void);
extern void isr36(void); extern void isr37(void); extern void isr38(void); extern void isr39(void);
extern void isr40(void); extern void isr41(void); extern void isr42(void); extern void isr43(void);
extern void isr44(void); extern void isr45(void); extern void isr46(void); extern void isr47(void);
extern void isr128(void);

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

    /* Array of function pointers to first 48 ISR stubs */
    void (*isrs[48])(void) = {
        isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7,
        isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31,
        isr32, isr33, isr34, isr35, isr36, isr37, isr38, isr39,
        isr40, isr41, isr42, isr43, isr44, isr45, isr46, isr47
    };

    /* Register exception handlers (0-31) and legacy IRQs (32-47) */
    for (int i = 0; i < 48; i++) {
        uint8_t ist = (i == 8) ? 1 : 0; /* Vector 8 (Double Fault) uses IST1 stack */
        idt64_set_gate(i, (uint64_t)isrs[i], GDT64_KERNEL_CODE, ist, 0x8E); /* 64-bit Interrupt Gate, DPL 0 */
    }

    /* Register System Call Gate (Vector 128 / 0x80) with DPL 3 (0xEE) */
    idt64_set_gate(128, (uint64_t)isr128, GDT64_KERNEL_CODE, 0, 0xEE);

    /* Load IDTR */
    g_idtr.limit = sizeof(g_idt) - 1;
    g_idtr.base  = (uint64_t)g_idt;

    __asm__ volatile ("lidt %0" : : "m"(g_idtr));
}

