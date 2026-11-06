#include "idt64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../kernel/syscall64.h"
#include "../kernel/scheduler64.h"
#include "../kernel/process64.h"
#include "../drivers/ps2_64.h"

volatile bool g_expecting_page_fault = false;
volatile bool g_page_fault_occurred  = false;
volatile uint64_t g_page_fault_recovery_rip = 0;

volatile bool g_expecting_gp_fault = false;
volatile bool g_gp_fault_occurred  = false;
volatile uint64_t g_gp_fault_recovery_rip = 0;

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

void exception_handler64(registers64_t* regs) {
    if (!regs) return;

    /* Handle Syscall Dispatch (Vector 128 / 0x80) */
    if (regs->int_no == 128) {
        syscall64_handler(regs);
        return;
    }

    /* Handle PIT Timer Tick (Vector 32 / IRQ 0) */
    if (regs->int_no == 32) {
        scheduler64_tick(regs);
        return;
    }

    /* Handle PS/2 Keyboard (Vector 33 / IRQ 1) */
    if (regs->int_no == 33) {
        kbd64_irq_handler();
        outb(0x20, 0x20);
        return;
    }

    /* Handle PS/2 Mouse (Vector 44 / IRQ 12) */
    if (regs->int_no == 44) {
        mouse64_irq_handler();
        outb(0xA0, 0x20);
        outb(0x20, 0x20);
        return;
    }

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
            serial64_printf("[SECURITY] #GP (General Protection Fault) in User Process '%s' (PID %d) at RIP 0x%x, Error: 0x%x!\n",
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
            serial64_printf("[SECURITY] #PF (Page Fault) in User Process '%s' (PID %d) at RIP 0x%x, CR2: 0x%x, Error: 0x%x!\n",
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

        fbconsole64_set_color(0x00EF4444, 0x000F172A); /* Red on Navy */
        fbconsole64_printf("\n*** KERNEL PANIC: Page Fault (#PF) at 0x%x ***\n", regs->rip);
        fbconsole64_printf("Fault Address (CR2): 0x%x | Error: 0x%x\n", fault_addr, regs->err_code);
    } else if (regs->cs == 0x1B || (regs->cs & 3) == 3) {
        /* General User Mode Exception (e.g. #UD Invalid Opcode, #DE Divide Error) */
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

