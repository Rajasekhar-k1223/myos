# ELSEA OS – Sprint 4 Phase 3 Report
# Memory Safety, Allocation & Long-Mode Paging Audit

## 1. Executive Summary

This report documents the memory architecture and safety verification for the 64-bit kernel filesystem layer. All memory allocations, page mappings, and static variables were audited to ensure complete isolation and zero corruption across UEFI handoff and long-mode transitions.

## 2. Kernel Memory Layout

| Virtual Address Range | Physical Address Range | Purpose | Mapping Type |
| :--- | :--- | :--- | :--- |
| `0x0000000000000000 - 0x00000000FFFFFFFF` | `0x00000000 - 0xFFFFFFFF` | Low 4 GiB Identity Mapping | 2 MiB Huge Pages (PML4 -> PDPT -> PD) |
| `0x0000000001000000 - 0x000000000100E000` | `0x01000000 - 0x0100E000` | Kernel Code, Rodata, Data | 4 KiB Pages (R/X and R/W) |
| `0x0000000002000000 - 0x0000000002100000` | Dynamic Frames | Kernel Heap (`heap64`, 1 MiB) | 4 KiB Pages (R/W) |
| `0x0000000004000000 - 0x000000000400C800` | `0x04000000 - 0x0400C800` | Initrd Payload (`initrd64.tar`) | Reserved by PMM64 |
| `0x0000000080000000 - 0x00000000803E8000` | `0x80000000 - 0x803E8000` | GOP Framebuffer (1280x800x32) | 2 MiB / 4 KiB Uncached MMIO |
| `0xFFFFFFFF80000000 - 0xFFFFFFFF8000E000` | `0x01000000 - 0x0100E000` | Higher-Half Kernel Alias | PML4[511] |

## 3. Critical Fix: Early BSS Zeroing

During Sprint 4 Phase 3 integration, an issue was identified where static variables in `.bss` (such as `s_persistent_active` and `s_ext2_dev`) retained uninitialized garbage left in memory by UEFI firmware prior to `ExitBootServices`. 

This was resolved by defining `_bss_start` and `_bss_end` in `linker64.ld` and adding an explicit assembly zeroing loop in `src/arch/x86_64/boot/entry.S`:
```assembly
    lea _bss_start(%rip), %rdi
    lea _bss_end(%rip), %rcx
    sub %rdi, %rcx
    shr $3, %rcx
    xor %rax, %rax
    rep stosq
```
This guarantees that all kernel static state begins in a verified zeroed state.

## 4. Heap Allocator Safety (`heap64.c`)

- Freelist-based first-fit allocator backed by demand-allocated physical frames (`pmm64_alloc_frame`) mapped into virtual space (`vmm64_map_page`).
- Headers prepend each allocated chunk with magic signature `0x48454150` ("HEAP") to detect double-free and buffer corruption.
- All temporary buffers allocated during block/inode read-writes are strictly freed via `kfree64`.

