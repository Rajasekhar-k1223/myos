# ELSEA OS – CPU & Memory Architecture Validation Report
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **AUDITED & CLASSIFIED (QEMU VALIDATED / HARDWARE UNTESTED)**

---

## 1. Executive Summary

This report delivers a deep architectural audit of the CPU instruction set requirements, memory management subsystems, page table configuration, and floating-point initialization in ELSEA OS 1.0.4.

A critical finding of this audit is that **ELSEA OS requires an Intel i686 (Pentium Pro, Pentium II, or later) processor**. The compiled kernel binary contains conditional move (`cmov`) instructions emitted by the GCC code generator. Consequently, the OS cannot execute on earlier 32-bit x86 CPUs (such as the 80386, 80486, or original Pentium 586). Furthermore, the OS requires an x87 floating-point unit (FPU) for graphical rendering with LVGL.

---

## 2. Instruction Set Architecture & Minimum CPU Requirements

### 2.1 Compiler Flags and Instruction Emission
The ELSEA OS kernel is compiled using GCC with the following flags (`Makefile` line 3):
```makefile
CC     = gcc -m32
CFLAGS = -m32 -std=gnu99 -ffreestanding -O0 -g -Wall -Wextra -Isrc -Isrc/storage -Isrc/installer_engine -Ilvgl -fno-pie -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
```
Because no specific `-march=i386` or `-march=i586` flag was specified, the modern 64-bit host GCC toolchain (`x86_64-linux-gnu-gcc -m32`) defaults to an **i686 architecture baseline** with conditional move instructions enabled.

### 2.2 Binary Instruction Audit (`objdump -d elsea.bin`)
Disassembly of `elsea.bin` reveals numerous conditional move instructions:
```text
  1013f4:       0f 47 c2        cmova  %edx,%eax
  109584:       0f 48 c2        cmovs  %edx,%eax
  10b173:       0f 4c c2        cmovl  %edx,%eax
  10d236:       0f 46 c2        cmovbe %edx,%eax
  113809:       0f 4c c2        cmovl  %edx,%eax
  114d4e:       0f 48 c2        cmovs  %edx,%eax
  1170ff:       0f 48 c2        cmovs  %edx,%eax
  1184ed:       0f 48 c2        cmovs  %edx,%eax
  11af9d:       0f 48 c2        cmovs  %edx,%eax
```
The `cmov` instruction was introduced in 1995 with the Intel Pentium Pro (P6 microarchitecture / Family 6). Any attempt to execute these opcodes on an 80386 or 80486 results in an **Invalid Opcode Exception (#UD / INT 6)**.

### 2.3 Floating-Point Unit (FPU / x87) Audit
ELSEA OS initializes the math coprocessor in `src/kernel.c`:
```text
  1012db:       db e3           fninit
  110dc0:       d9 ee           fldz
  110dc2:       d9 98 dc 00 00  fstps  0xdc(%eax)
  114f9a:       d9 e8           fld1
```
The kernel executes `fninit` during early startup to clear FPU status words and initialize control registers. The LVGL graphics engine utilizes floating-point calculations for animations, matrix transforms, and coordinate calculations. An x87 hardware coprocessor is therefore mandatory.

### 2.4 Vector Instructions (SSE / AVX)
- Disassembly confirms **zero SSE/AVX vector instructions** (`movaps`, `xorps`, `addss`) in `elsea.bin`.
- Vector registers (`XMM0`–`XMM7`) and control register `CR4.OSFXSR` do not need to be initialized by the kernel for basic operations, avoiding state-save overhead during context switches.

### 2.5 CPU Compatibility Classification
| Processor Class | Year | Instruction Support | Compatibility Verdict |
|---|---|---|---|
| **Intel 80386 / 80486** | 1985–1989 | Lacks CMOV, lacks built-in FPU (386) | **Unsupported (Crashes on #UD)** |
| **Intel Pentium (P5 / 586)** | 1993 | Has FPU, lacks CMOV | **Unsupported (Crashes on #UD)** |
| **Intel Pentium Pro / II / III (i686)** | 1995–1999 | Has FPU, has CMOV | **Minimum Supported Hardware** |
| **Intel Pentium 4 / Core 2 / Core i3/i5/i7** | 2000–2019 | Full backwards compatibility | **Supported in CSM / Legacy BIOS mode** |
| **Intel Core Ultra (Meteor Lake)** | 2024 | CPU supports i686; firmware lacks CSM | **Blocked by Class 3 UEFI firmware** |

---

## 3. Memory Architecture & Subsystem Audit

### 3.1 Multiboot2 Memory Map Parsing
During boot, the kernel parses the Multiboot2 memory tag (`type 6`, `struct mb2_tag_mmap`).
- Memory entries are classified as:
  - `MB2_MEMORY_AVAILABLE` (Type 1): Usable RAM given to the physical page allocator.
  - `MB2_MEMORY_RESERVED` (Type 2): BIOS/ACPI reserved areas (preserved untouched).
  - `MB2_MEMORY_ACPI_RECLAIMABLE` (Type 3): Reclaimable ACPI tables.
  - `MB2_MEMORY_NVS` (Type 4): Non-volatile storage reserved.

### 3.2 Global Descriptor Table (GDT)
The GDT (`src/gdt.c`) configures flat 32-bit protected mode segments:
- Segment `0x08`: Kernel Code Segment (Base `0x00000000`, Limit `0xFFFFFFFF`, DPL 0, R/X).
- Segment `0x10`: Kernel Data Segment (Base `0x00000000`, Limit `0xFFFFFFFF`, DPL 0, R/W).
- Segment `0x18`: User Code Segment (Base `0x00000000`, Limit `0xFFFFFFFF`, DPL 3, R/X).
- Segment `0x20`: User Data Segment (Base `0x00000000`, Limit `0xFFFFFFFF`, DPL 3, R/W).
- Segment `0x28`: Task State Segment (TSS) for hardware privilege transitions.

### 3.3 Interrupt Descriptor Table (IDT)
The IDT (`src/idt.c`) configures 256 interrupt gates:
- Vectors 0–31: CPU exceptions (including Double Fault `#DF` vector 8, Page Fault `#PF` vector 14, General Protection `#GP` vector 13, and Invalid Opcode `#UD` vector 6).
- Vectors 32–47: Remapped PIC IRQs (IRQ 0 = Vector 32, IRQ 1 = Keyboard, IRQ 12 = PS/2 Mouse, IRQ 14 = Primary ATA).
- Vector 128 (`0x80`): System call dispatch gate for userspace applications.

### 3.4 Paging and Page-Table Layout
ELSEA OS implements two-level 32-bit paging (`CR0.PG = 1`, `CR4.PAE = 0`):
- Page size: 4 KiB (`0x1000` bytes).
- Page Directory: Allocated at page boundary.
- **Identity Mappings:**
  - Lower 16 MiB: Identity mapped (`0x00000000` – `0x01000000`) with Supervisor R/W permissions to cover kernel code, GDT, IDT, BIOS data areas, and lower heap.
  - Linear Framebuffer: Dynamically mapped in `src/paging.c`:
    ```c
    uint32_t fb_addr = vesa_get_fb_addr() & ~0xFFF;
    uint32_t fb_size = vesa_get_fb_size();
    for (uint32_t i = 0; i < fb_size + 4096; i += 4096) {
        paging_map_page(fb_addr + i, fb_addr + i, 3);
    }
    ```
    This ensures that high physical framebuffer addresses (typically allocated above `0xE0000000` or `0xFD000000` by PCI BARs) can be directly written by the compositor and LVGL display flush routine.

### 3.5 Physical Page Allocator (PMM) & Kernel Heap
- **PMM:** Bitmap-based physical frame allocator tracking 4 KiB pages across available physical RAM.
- **Kernel Heap (`kmalloc`/`kfree`):** Provides dynamic heap memory for kernel objects, VFS nodes, EXT2 inode caches, and LVGL display buffers.
- Stress testing under QEMU demonstrated zero heap fragmentation failures during 3 consecutive cold boot cycles and intensive directory traversals.

---

## 4. Hardware Validation Status

| Subsystem | Validation Status | Evidence |
|---|---|---|
| **i686 Instruction Set** | **QEMU Validated** | Verified under QEMU i386 target. Untested on physical hardware due to firmware boot blocker. |
| **x87 FPU Initialization** | **QEMU Validated** | Verified working with LVGL rendering in QEMU. |
| **Paging & Framebuffer Mapping** | **QEMU Validated** | Identity mapping and high VBE LFB successfully mapped without page faults. |
| **Physical RAM Mapping** | **QEMU Validated** | Parsed Multiboot2 memory tags up to 2048 MiB. |
| **Bare-Metal Physical Hardware** | **Blocked by unavailable hardware** | Intel Core Ultra host lacks CSM to bootstrap 32-bit protected mode kernel. |
