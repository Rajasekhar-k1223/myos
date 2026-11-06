.global _start64
.type _start64, @function

.extern kmain64

.section .text.boot, "ax"
.code64

_start64:
    /* Ensure interrupts are disabled */
    cli
    cld

    /* Set up early 64-bit kernel stack (16-byte aligned) */
    lea stack_top(%rip), %rsp
    xor %rbp, %rbp

    /* Preserve RDI (boot_info pointer) across registers */
    mov %rdi, %r12

    /* Clear BSS section */
    lea _bss_start(%rip), %rdi
    lea _bss_end(%rip), %rcx
    sub %rdi, %rcx
    shr $3, %rcx
    xor %rax, %rax
    rep stosq

    /* Verify 64-bit Long Mode:
       Query IA32_EFER MSR (0xC0000080) and check LMA (bit 10) */
    mov $0xC0000080, %ecx
    rdmsr
    test $(1 << 10), %eax
    jz .fail_no_long_mode

    /* Enable SSE in CR4 (OSFXSR=bit 9, OSXMMEXCPT=bit 10) */
    mov %cr4, %rax
    or $((1 << 9) | (1 << 10)), %rax
    mov %rax, %cr4

    /* Clear CR0.EM (bit 2) and set CR0.MP (bit 1) */
    mov %cr0, %rax
    and $~(1 << 2), %rax
    or $(1 << 1), %rax
    mov %rax, %cr0

    /* Re-align stack before call per AMD64 ABI (RSP must be 16-byte aligned before CALL) */
    and $~0xF, %rsp

    /* Pass boot_info pointer to kmain64 in RDI */
    mov %r12, %rdi
    call kmain64

    /* Safe halt loop if kmain64 returns */
.safe_halt:
    cli
    hlt
    jmp .safe_halt

.fail_no_long_mode:
    /* Output error marker 'E' 'R' 'R' to COM1 (0x3F8) */
    mov $0x3F8, %dx
    mov $'E', %al
    out %al, (%dx)
    mov $'R', %al
    out %al, (%dx)
    jmp .safe_halt

.section .bss
.align 16
stack_bottom:
    .skip 65536   /* 64 KiB early kernel stack */
stack_top:

.section .note.GNU-stack,"",@progbits
