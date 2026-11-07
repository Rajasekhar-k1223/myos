#include "idt64.h"
#include "apic64.h"
#include "apic_timer64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../kernel/syscall64.h"
#include "../kernel/scheduler64.h"
#include "../kernel/process64.h"
#include "../drivers/ps2_64.h"
#include <string.h>

volatile bool g_expecting_page_fault = false;
volatile bool g_page_fault_occurred  = false;
volatile uint64_t g_page_fault_recovery_rip = 0;

volatile bool g_expecting_gp_fault = false;
volatile bool g_gp_fault_occurred  = false;
volatile uint64_t g_gp_fault_recovery_rip = 0;

static interrupt_handler_t s_interrupt_handlers[256];
static const char* s_handler_names[256];

static const char* exception_names[32] = {
    "Divide-by-Zero (#DE)",
    "Debug (#DB)",
    "Non-Maskable Interrupt (NMI)",
    "Breakpoint (#BP)",
    "Overflow (#OF)",
    "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)",
    "Device Not Available (#NM)",
    "Double Fault (#DF)",
    "Coprocessor Segment Overrun",
    "Invalid TSS (#TS)",
    "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)",
    "General Protection Fault (#GP)",
    "Page Fault (#PF)",
    "Reserved",
    "x87 FPU Floating-Point Error (#MF)",
    "Alignment Check (#AC)",
    "Machine Check (#MC)",
    "SIMD Floating-Point Exception (#XM)",
    "Virtualization Exception (#VE)",
    "Control Protection Exception (#CP)",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved",
    "Hypervisor Injection Exception",
    "VMM Communication Exception",
    "Security Exception",
    "Reserved"
};

int interrupt_register(uint8_t vector, interrupt_handler_t handler, const char* name) {
    if (vector < 32 || vector == 128) {
        serial64_printf("[IDT64] Cannot register handler for architectural vector %d\n", vector);
        return -1;
    }
    s_interrupt_handlers[vector] = handler;
    s_handler_names[vector] = name ? name : "unnamed";
    return 0;
}

int interrupt_unregister(uint8_t vector) {
    if (vector < 32 || vector == 128) return -1;
    s_interrupt_handlers[vector] = NULL;
    s_handler_names[vector] = NULL;
    return 0;
}

void interrupt_send_eoi(uint8_t vector) {
    if (apic64_is_active()) {
        apic64_eoi();
    } else {
        if (vector >= 40) {
            outb(0xA0, 0x20);
        }
        outb(0x20, 0x20);
    }
}

static void default_kbd_handler(registers64_t* regs) {
    (void)regs;
    kbd64_irq_handler();
}

static void default_mouse_handler(registers64_t* regs) {
    (void)regs;
    mouse64_irq_handler();
}

void exception_handler64(registers64_t* regs) {
    if (!regs) return;

    /* 1. Handle Syscall Dispatch (Vector 128 / 0x80) */
    if (regs->int_no == 128) {
        syscall64_handler(regs);
        return;
    }

    /* 2. Handle Local APIC Spurious Interrupt (Vector 255 / 0xFF) */
    if (regs->int_no == 255) {
        apic64_handle_spurious();
        /* Intel SDM Vol 3A, 10.9: Do NOT send EOI on spurious interrupts */
        return;
    }

    /* 3. Handle Local APIC Error Interrupt (Vector 254 / 0xFE) */
    if (regs->int_no == 254) {
        apic64_handle_error();
        return;
    }

    /* 4. External Hardware Interrupts (Vectors 32 - 253) */
    if (regs->int_no >= 32) {
        uint8_t vec = (uint8_t)regs->int_no;

        /* Auto-register default handlers on first invocation if unassigned */
        if (!s_interrupt_handlers[vec]) {
            if (vec == 32) {
                s_interrupt_handlers[32] = scheduler64_tick;
                s_handler_names[32] = "PIT Timer (Legacy)";
            } else if (vec == 33) {
                s_interrupt_handlers[33] = default_kbd_handler;
                s_handler_names[33] = "PS/2 Keyboard";
            } else if (vec == 44) {
                s_interrupt_handlers[44] = default_mouse_handler;
                s_handler_names[44] = "PS/2 Mouse";
            } else if (vec == 64) {
                s_interrupt_handlers[64] = apic_timer64_handler;
                s_handler_names[64] = "APIC Timer";
            }
        }

        if (s_interrupt_handlers[vec]) {
            s_interrupt_handlers[vec](regs);
        } else {
            serial64_printf("[INTR] Unhandled hardware interrupt vector %d\n", vec);
        }

        /*
         * Send EOI for non-timer device interrupts.
         * Note: Timer interrupts (vector 32 or 64) handle their own EOI inside scheduler64_tick
         * before task switching to avoid preempting with an unacknowledged APIC interrupt.
         */
        if (vec != 32 && vec != 64) {
            interrupt_send_eoi(vec);
        }
        return;
    }

    /* 5. Architectural CPU Exceptions (Vectors 0 - 31) */

    /* Handle General Protection Fault (#GP, Vector 13) */
    if (regs->int_no == 13) {
        if (g_expecting_gp_fault) {
            g_gp_fault_occurred = true;
            serial64_printf("[GP-TEST] Caught expected #GP! Error Code: 0x%x, RIP: 0x%x\n",
                            regs->err_code, regs->rip);
            if (g_gp_fault_recovery_rip != 0) {
                regs->rip = g_gp_fault_recovery_rip;
                return;
            }
        }

        /* Check if exception occurred in User Mode (Ring 3, CS = 0x1B) */
        if (regs->cs == 0x1B || (regs->cs & 3) == 3) {
            process64_t* cur = process64_get_current();
            serial64_printf("[SECURITY] #GP in User Process '%s' (PID %d) at RIP 0x%x, Error: 0x%x!\n",
                            cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip, regs->err_code);
            fbconsole64_printf("\n[USER FAULT] #GP in process '%s' (PID %d) at 0x%x. Terminating.\n",
                               cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip);
            process64_exit(132); /* Terminate user process (SIGILL) */
            scheduler64_switch(regs);
            return;
        }
    }

    /* Handle Page Fault (#PF, Vector 14) */
    if (regs->int_no == 14) {
        uint64_t fault_addr = read_cr2();

        if (g_expecting_page_fault) {
            g_page_fault_occurred = true;
            serial64_printf("[PF-TEST] Caught expected page fault! CR2: 0x%x, Error Code: 0x%x, RIP: 0x%x\n",
                            fault_addr, regs->err_code, regs->rip);
            fbconsole64_printf("[PF] Caught expected Page Fault at 0x%x (Code 0x%x)\n",
                               fault_addr, regs->err_code);

            /* Recover by diverting RIP to recovery destination */
            if (g_page_fault_recovery_rip != 0) {
                regs->rip = g_page_fault_recovery_rip;
                return;
            }
        }

        /* Check if exception occurred in User Mode (Ring 3, CS = 0x1B) */
        if (regs->cs == 0x1B || (regs->cs & 3) == 3) {
            process64_t* cur = process64_get_current();
            serial64_printf("[SECURITY] #PF in User Process '%s' (PID %d) at RIP 0x%x, CR2: 0x%x, Error: 0x%x!\n",
                            cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip, fault_addr, regs->err_code);
            fbconsole64_printf("\n[USER FAULT] #PF in process '%s' (PID %d) at 0x%x (CR2: 0x%x). Terminating.\n",
                               cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip, fault_addr);
            process64_exit(139); /* Terminate user process (SIGSEGV) */
            scheduler64_switch(regs);
            return;
        }

        /* Fatal Page Fault in Kernel Mode */
        serial64_print("\n=======================================================\n");
        serial64_printf("FATAL EXCEPTION: Kernel Page Fault (#PF) at RIP 0x%x\n", regs->rip);
        serial64_printf("Faulting Linear Address (CR2): 0x%x\n", fault_addr);
        serial64_printf("Page Fault Error Code: 0x%x (P=%d, W=%d, U=%d, R=%d, I=%d)\n",
                        regs->err_code,
                        (regs->err_code & 1),
                        (regs->err_code >> 1) & 1,
                        (regs->err_code >> 2) & 1,
                        (regs->err_code >> 3) & 1,
                        (regs->err_code >> 4) & 1);
        serial64_print("=======================================================\n");

        fbconsole64_set_color(0x00EF4444, 0x000F172A);
        fbconsole64_printf("\n*** KERNEL PANIC: Page Fault (#PF) at 0x%x ***\n", regs->rip);
        fbconsole64_printf("Fault Address (CR2): 0x%x | Error: 0x%x\n", fault_addr, regs->err_code);
    } else if (regs->cs == 0x1B || (regs->cs & 3) == 3) {
        /* General User Mode Exception */
        const char* name = (regs->int_no < 32) ? exception_names[regs->int_no] : "Fault";
        process64_t* cur = process64_get_current();
        serial64_printf("[SECURITY] Exception %s (Vector %d) in User Process '%s' (PID %d) at RIP 0x%x, Error: 0x%x!\n",
                        name, regs->int_no, cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip, regs->err_code);
        fbconsole64_printf("\n[USER FAULT] %s (Vector %d) in process '%s' (PID %d) at 0x%x. Terminating.\n",
                           name, regs->int_no, cur ? cur->name : "unknown", cur ? cur->pid : 0, regs->rip);
        int exit_code = (regs->int_no == 6) ? 132 : (regs->int_no == 0 ? 136 : (128 + regs->int_no));
        process64_exit(exit_code);
        scheduler64_switch(regs);
        return;
    } else {
        const char* name = (regs->int_no < 32) ? exception_names[regs->int_no] : "Interrupt";
        serial64_print("\n=======================================================\n");
        serial64_printf("FATAL EXCEPTION %d: %s at RIP 0x%x\n", regs->int_no, name, regs->rip);
        serial64_printf("Error Code: 0x%x, CS: 0x%x, RFLAGS: 0x%x, RSP: 0x%x, SS: 0x%x\n",
                        regs->err_code, regs->cs, regs->rflags, regs->rsp, regs->ss);
        serial64_printf("RAX: 0x%x  RBX: 0x%x  RCX: 0x%x  RDX: 0x%x\n", regs->rax, regs->rbx, regs->rcx, regs->rdx);
        serial64_printf("RSI: 0x%x  RDI: 0x%x  RBP: 0x%x  R8:  0x%x\n", regs->rsi, regs->rdi, regs->rbp, regs->r8);
        serial64_printf("R9:  0x%x  R10: 0x%x  R11: 0x%x  R12: 0x%x\n", regs->r9, regs->r10, regs->r11, regs->r12);
        serial64_printf("R13: 0x%x  R14: 0x%x  R15: 0x%x\n", regs->r13, regs->r14, regs->r15);
        serial64_print("=======================================================\n");

        fbconsole64_set_color(0x00EF4444, 0x000F172A);
        fbconsole64_printf("\n*** KERNEL PANIC: %s (Vector %d) at 0x%x ***\n", name, regs->int_no, regs->rip);
        fbconsole64_printf("Error: 0x%x, RSP: 0x%x, RFLAGS: 0x%x\n", regs->err_code, regs->rsp, regs->rflags);
    }

    /* Halt CPU */
    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}
