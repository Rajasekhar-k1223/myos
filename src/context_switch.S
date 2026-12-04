.section .note.GNU-stack,"",@progbits

.section .text

/*
 * void context_switch(cpu_context_t* old, cpu_context_t* new);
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
    /* Arguments: [esp+4] = old ctx ptr, [esp+8] = new ctx ptr */
    mov  4(%esp),  %eax      /* eax = old */
    mov  8(%esp),  %ecx      /* ecx = new */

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
    /* save EFLAGS */
    pushf
    pop  %edx
    mov  %edx,  36(%eax)

    /* ── Restore new task ── */
    mov   0(%ecx), %edi
    mov   4(%ecx), %esi
    mov   8(%ecx), %ebp
    mov  16(%ecx), %ebx
    mov  20(%ecx), %edx
    /* Restore the new stack before restoring IF. If the new EFLAGS enables
     * interrupts, any interrupt must land on the new task's valid stack. */
    mov  12(%ecx), %esp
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
