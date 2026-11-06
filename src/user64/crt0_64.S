.code64
.global _start
.extern main
.extern sys_exit

.section .text
_start:
    /* Align stack to 16 bytes for System V AMD64 ABI */
    andq $-16, %rsp

    /* Call main(0, NULL) */
    xorq %rdi, %rdi
    xorq %rsi, %rsi
    call main

    /* Call sys_exit(return_value) */
    movq %rax, %rdi
    call sys_exit

1:
    /* Trap if exit returns */
    hlt
    jmp 1b

.section .note.GNU-stack,"",@progbits

