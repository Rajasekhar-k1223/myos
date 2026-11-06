.code64
.global ring3_enter64
.type ring3_enter64, @function

/*
 * void ring3_enter64(uint64_t rip, uint64_t rsp, uint64_t cr3, uint64_t arg);
 * RDI: rip (user entry)
 * RSI: rsp (user stack)
 * RDX: cr3 (page directory base)
 * RCX: arg (passed to user entry in RDI)
 */
ring3_enter64:
    cli

    /* Switch CR3 if non-zero */
    testq %rdx, %rdx
    jz 1f
    movq %rdx, %cr3
1:
    /* Load user data segment selectors (0x20 | 3 = 0x23) */
    movw $0x23, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs

    /* Save parameters before clearing registers */
    movq %rdi, %r11  /* R11 = target RIP */
    movq %rsi, %r12  /* R12 = target RSP */
    movq %rcx, %r13  /* R13 = user argument */

    /* Construct IRETQ frame on kernel stack */
    /* Stack format: SS, RSP, RFLAGS, CS, RIP */
    pushq $0x23              /* SS: User Data (Ring 3) */
    pushq %r12               /* RSP: User Stack */
    pushq $0x202             /* RFLAGS: Interrupts enabled (IF=1, reserved bit 1=1) */
    pushq $0x1B              /* CS: User Code (0x18 | 3 = 0x1B) */
    pushq %r11              /* RIP: User Entry Point */

    /* Pass argument in RDI to user mode */
    movq %r13, %rdi

    /* Clean all other general registers to prevent kernel information leakage */
    xorq %rax, %rax
    xorq %rbx, %rbx
    xorq %rcx, %rcx
    xorq %rdx, %rdx
    xorq %rsi, %rsi
    xorq %rbp, %rbp
    xorq %r8,  %r8
    xorq %r9,  %r9
    xorq %r10, %r10
    xorq %r11, %r11
    xorq %r12, %r12
    xorq %r13, %r13
    xorq %r14, %r14
    xorq %r15, %r15

    /* Execute IRETQ into Ring 3 */
    iretq

.section .note.GNU-stack,"",@progbits

