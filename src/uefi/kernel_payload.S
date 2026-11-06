.section .rodata
.global g_embedded_kernel64_start
.global g_embedded_kernel64_end
.global g_embedded_kernel64_size
.align 16
g_embedded_kernel64_start:
.incbin "kernel64.bin"
g_embedded_kernel64_end:
g_embedded_kernel64_size:
.quad g_embedded_kernel64_end - g_embedded_kernel64_start

.section .note.GNU-stack,"",@progbits

