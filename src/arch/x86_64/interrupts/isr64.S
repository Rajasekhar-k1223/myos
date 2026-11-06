.code64

.extern exception_handler64

.macro ISR_NOERRCODE num
.global isr\num
isr\num:
    pushq $0            /* Dummy error code */
    pushq $\num         /* Interrupt number */
    jmp isr_common_stub
.endm

.macro ISR_ERRCODE num
.global isr\num
isr\num:
    pushq $\num         /* Interrupt number */
    jmp isr_common_stub
.endm

ISR_NOERRCODE 0   /* #DE Divide by zero */
ISR_NOERRCODE 1   /* #DB Debug */
ISR_NOERRCODE 2   /* NMI */
ISR_NOERRCODE 3   /* #BP Breakpoint */
ISR_NOERRCODE 4   /* #OF Overflow */
ISR_NOERRCODE 5   /* #BR Bound range */
ISR_NOERRCODE 6   /* #UD Invalid opcode */
ISR_NOERRCODE 7   /* #NM Device not available */
ISR_ERRCODE   8   /* #DF Double fault */
ISR_NOERRCODE 9   /* Coprocessor segment overrun */
ISR_ERRCODE   10  /* #TS Invalid TSS */
ISR_ERRCODE   11  /* #NP Segment not present */
ISR_ERRCODE   12  /* #SS Stack-segment fault */
ISR_ERRCODE   13  /* #GP General protection fault */
ISR_ERRCODE   14  /* #PF Page fault */
ISR_NOERRCODE 15  /* Reserved */
ISR_NOERRCODE 16  /* #MF x87 FPU error */
ISR_ERRCODE   17  /* #AC Alignment check */
ISR_NOERRCODE 18  /* #MC Machine check */
ISR_NOERRCODE 19  /* #XM SIMD exception */
ISR_NOERRCODE 20
ISR_ERRCODE   21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_ERRCODE   30
ISR_NOERRCODE 31

/* Standard user interrupt gates 32-47 (remapped PIC / timers) */
ISR_NOERRCODE 32
ISR_NOERRCODE 33
ISR_NOERRCODE 34
ISR_NOERRCODE 35
ISR_NOERRCODE 36
ISR_NOERRCODE 37
ISR_NOERRCODE 38
ISR_NOERRCODE 39
ISR_NOERRCODE 40
ISR_NOERRCODE 41
ISR_NOERRCODE 42
ISR_NOERRCODE 43
ISR_NOERRCODE 44
ISR_NOERRCODE 45
ISR_NOERRCODE 46
ISR_NOERRCODE 47

/* Vector 128 (0x80) for 64-bit Syscall Interface */
ISR_NOERRCODE 128

isr_common_stub:
    /* Save all 64-bit general purpose registers */
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    /* Pass pointer to registers64_t in RDI (SysV AMD64 ABI) */
    mov %rsp, %rdi
    cld
    call exception_handler64

    /* Restore registers */
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    /* Clean up interrupt number and error code */
    addq $16, %rsp

    /* Return from 64-bit interrupt */
    iretq

.section .note.GNU-stack,"",@progbits
