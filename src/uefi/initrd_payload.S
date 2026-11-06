.section .rodata
.global g_embedded_initrd64_start
.global g_embedded_initrd64_end
.global g_embedded_initrd64_size
.align 16
g_embedded_initrd64_start:
.incbin "initrd64.tar"
g_embedded_initrd64_end:
g_embedded_initrd64_size:
.quad g_embedded_initrd64_end - g_embedded_initrd64_start

.section .note.GNU-stack,"",@progbits

