#ifndef ELSEA_X86_64_IDT64_H
#define ELSEA_X86_64_IDT64_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed)) idt64_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) idt64_ptr_t;

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) registers64_t;

typedef void (*interrupt_handler_t)(registers64_t* regs);

void idt64_init(void);
void idt64_set_gate(int num, uint64_t handler, uint16_t selector, uint8_t ist, uint8_t flags);

int  interrupt_register(uint8_t vector, interrupt_handler_t handler, const char* name);
int  interrupt_unregister(uint8_t vector);
void interrupt_send_eoi(uint8_t vector);
void exception_handler64(registers64_t* regs);

/* Test flags for deliberate fault verification */
extern volatile bool g_expecting_page_fault;
extern volatile bool g_page_fault_occurred;
extern volatile bool g_expecting_gp_fault;
extern volatile bool g_gp_fault_occurred;

#endif /* ELSEA_X86_64_IDT64_H */
