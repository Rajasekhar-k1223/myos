# ELSEA OS – Shared Subsystem Portability Analysis
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Architecture Migration Strategy**
**Status: Certified / Implementation Complete**

---

## 1. Architectural Context

Under **Option C (Modular Dual-Boot Architecture)**, ELSEA OS maintains two distinct execution pathways:
1. **32-bit Legacy BIOS:** Targets traditional IBM PC-compatible systems via MBR, GRUB BIOS, Multiboot2, and 32-bit protected mode (`elsea.bin`, `elsea.iso`).
2. **64-bit UEFI:** Targets modern UEFI Class 3 bare metal via GPT, `BOOTX64.EFI`, and native x86-64 Long Mode (`kernel64.bin`).

To maximize code reusability and prevent diverging codebases, subsystems are categorized into **Architecture-Specific Layers** and **Portable Core Subsystems**.

---

## 2. Subsystem Partitioning Matrix

| Subsystem | 32-Bit BIOS Implementation | Native 64-Bit Implementation | Portability Status |
|---|---|---|:---:|
| **Entry Point & Assembly** | `src/boot.S` (Multiboot2 header) | `src/arch/x86_64/boot/entry.S` | **Arch-Specific** |
| **Linker Configuration** | `src/linker.ld` (1 MiB base, 32-bit) | `src/arch/x86_64/boot/linker64.ld` (16 MiB) | **Arch-Specific** |
| **CPU Segments & GDT** | `src/gdt.c`, `src/tss.c` | `src/arch/x86_64/cpu/gdt64.c` | **Arch-Specific** |
| **Interrupts & Exceptions** | `src/idt.c`, `src/isr.S` (8-byte gates) | `src/arch/x86_64/interrupts/idt64.c`, `isr64.S` | **Arch-Specific** |
| **Physical Memory (PMM)** | `src/pmm.c` (BIOS E820 map) | `src/arch/x86_64/memory/pmm64.c` (UEFI map) | **Arch-Specific** |
| **Virtual Memory (Paging)** | `src/paging.c` (2-level 32-bit paging) | `src/arch/x86_64/memory/vmm64.c` (4-level PML4) | **Arch-Specific** |
| **Display Hardware Driver**| `src/vesa.c` (VBE 1024x768 via INT 10h) | `src/arch/x86_64/drivers/fbconsole64.c` (GOP) | **Arch-Specific** |
| **Serial Telemetry** | `src/kernel.c` (COM1 inline) | `src/arch/x86_64/drivers/serial64.c` | **Portable C Interface** |
| **String & Memory Lib** | `src/string.c` | `src/arch/x86_64/kernel/string64.c` | **Fully Portable** |
| **Panic & Diagnostics** | `src/kernel.c` | `src/arch/x86_64/kernel/panic64.c` | **Abstracted** |
| **Virtual Filesystem (VFS)** | `src/vfs.c` | Planned for Phase 3 (`src/vfs.c`) | **Fully Portable** |
| **EXT2 Filesystem Driver** | `src/ext2.c` | Planned for Phase 3 (`src/ext2.c`) | **Fully Portable** |
| **Initrd TAR Filesystem** | `src/tar.c` | Planned for Phase 3 (`src/tar.c`) | **Fully Portable** |
| **Cryptographic Engine** | `src/crypto.c`, `src/fde.c` | Planned for Phase 4 | **Fully Portable** |
| **TrueType Font Engine** | `src/ttf.c` (stb_truetype) | Planned for Phase 4 | **Fully Portable** |
| **LVGL v8 Compositor** | `lvgl/`, `src/lv_desktop.c` | Planned for Phase 4 | **Fully Portable** |

---

## 3. Migration Strategy for Portable Subsystems

### Phase 2 Boundary (Current):
Phase 2 focused strictly on the essential CPU, memory, interrupt, and console foundation. No portable storage or desktop files were altered or contaminated with 64-bit hacks, preserving 100% stability of the 32-bit build.

### Phase 3 Plan (VFS, Storage & EXT2 Migration):
1. **Types Standardization:** Utilize `src/shared/types64.h` (`uint64_t`, `size_t`, `uintptr_t`) so `ext2.c` and `vfs.c` compile unmodified in both 32-bit (`-m32`) and 64-bit (`-m64`) targets.
2. **Storage Abstraction:** Implement AHCI SATA and NVMe storage drivers under `src/arch/x86_64/drivers/storage/` exposing the existing `storage_device_t` interface.
3. **Root Transition:** Re-use `rootfs.c` logic to mount the root filesystem dynamically from disk.

### Phase 4 Plan (Userland, Syscalls & Desktop):
1. **ELF64 Loader:** Extend `src/elf.c` to parse 64-bit ELF binaries.
2. **AMD64 `SYSCALL`/`SYSRET`:** Implement MSR `IA32_LSTAR` and `IA32_STAR` for high-performance 64-bit system calls, replacing legacy `INT 0x80`.
3. **Compositor Port:** Re-link the existing LVGL v8 codebase against the 64-bit GOP linear framebuffer.

