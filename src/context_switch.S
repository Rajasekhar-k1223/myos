.section .note.GNU-stack,"",@progbits

.section .text

/*
 * void context_switch(cpu_context_t* old, cpu_context_t* new,
 *                     int* old_cpu, uint32_t old_eflags);
 *
 * Save current CPU registers into *old, then restore from *new.
 * cpu_context_t layout (must match task.h):
 *   +0  edi
 *   +4  esi
 *   +8  ebp
 *   +12 esp  (saved ESP value, not used on restore — restored via stack)
 *   +16 ebx
 *   +20 edx
 *   +24 ecx
 *   +28 eax
 *   +32 eip
 *   +36 eflags
 */
.global context_switch
context_switch:
    /* Arguments: old ctx, new ctx, outgoing task cpu pointer, old EFLAGS */
    mov  4(%esp),  %eax      /* eax = old context */
    mov  8(%esp),  %ecx      /* ecx = new context */

    /* ── Save old task ── */
    mov  %edi,  0(%eax)
    mov  %esi,  4(%eax)
    mov  %ebp,  8(%eax)
    mov  %esp, 12(%eax)
    mov  %ebx, 16(%eax)
    mov  %edx, 20(%eax)
    /* EAX and ECX are caller-saved under the i386 C ABI. The switch routine
     * uses them as scratch registers, so they are intentionally not preserved. */
    movl $0, 24(%eax)
    movl $0, 28(%eax)
    /* save return address as EIP */
    mov  (%esp), %edx
    mov  %edx,  32(%eax)
    /* Preserve the flags captured before scheduler_lock disabled IF. */
    mov  16(%esp), %edx
    mov  %edx,  36(%eax)

    /* Keep the outgoing CPU pointer until after ESP leaves the old stack. */
    mov  12(%esp), %eax

    /* ── Restore new task ── */
    mov   0(%ecx), %edi
    mov   4(%ecx), %esi
    mov   8(%ecx), %ebp
    mov  16(%ecx), %ebx
    mov  20(%ecx), %edx
    /* Install the incoming stack before releasing the outgoing task's CPU
     * ownership. A reaper/other CPU may act as soon as cpu becomes -1. */
    mov  12(%ecx), %esp
    test %eax, %eax
    jz 1f
    movl $-1, (%eax)
1:
    /* Restore IF only after the new stack is active. */
    push 36(%ecx)
    popf
    /* jump to caller by popping return address from restored stack */
    ret

.global jump_usermode
jump_usermode:
    /* context_switch restored esp to our kernel stack, and jumped here */
    /* We placed an IRET frame on the stack: SS, ESP, EFLAGS, CS, EIP */
    /* Set up user data segments before returning to Ring 3 */
    mov $0x23, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    /* To cleanly jump to Ring 3, we just execute iret */
    iret

.global clone_context
clone_context:
    mov  4(%esp), %eax
    mov  %edi,  0(%eax)
    mov  %esi,  4(%eax)
    mov  %ebp,  8(%eax)
    mov  %esp, 12(%eax)
    mov  %ebx, 16(%eax)
    mov  %edx, 20(%eax)
    mov  %ecx, 24(%eax)
    mov  (%esp), %ecx
    mov  %ecx, 32(%eax) /* eip = return address */
    pushf
    pop  %ecx
    mov  %ecx, 36(%eax) /* eflags */
    ret
