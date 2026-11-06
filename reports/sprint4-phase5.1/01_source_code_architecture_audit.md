# ELSEA OS – Sprint 4 Phase 5.1 Report 01: Source-Code Architecture Audit

## 1. Executive Summary

This report delivers a thorough source-code architecture audit of the native x86-64 graphical desktop environment in ELSEA OS following the implementation of Sprint 4 Phase 5 and the functional hardening in Sprint 4 Phase 5.1. Every subsystem interface, memory boundary, and system call has been audited for compliance with freestanding microkernel isolation principles.

---

## 2. Component Inventory & Interface Verification

| Subsystem Component | Source Location | Compilation Target | Verification Finding |
| :--- | :--- | :--- | :--- |
| **GOP Framebuffer Driver** | `src/arch/x86_64/drivers/gfx64.c` | Kernel (`kernel64.bin`) | MMIO mapped, verified physical boundary checks |
| **PS/2 Keyboard & Mouse Driver**| `src/arch/x86_64/drivers/ps2_64.c` | Kernel (`kernel64.bin`) | IRQ 1 & 12 handlers, circular 256-event ring queue |
| **Graphics Syscalls (21, 22, 23)**| `src/arch/x86_64/kernel/syscall64.c` | Kernel (`kernel64.bin`) | `SYS_GFX_INFO`, `SYS_GFX_PRESENT`, `SYS_GET_EVENT` |
| **PML4 User Address Validation** | `src/arch/x86_64/memory/vmm64.c` | Kernel (`kernel64.bin`) | 4-level PML4, PDPT, PD, PT permission checks |
| **Freestanding LVGL v8 Port** | `src/user64/gui/lvgl_port/` | Userspace (`desktop64.elf`) | 4 MiB internal TLSF heap, zero host libc |
| **Desktop Shell & Compositor** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Top status panel, bottom dock, 5 windows |
| **Window Manager** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Interactive title dragging, focus, close/minimize |
| **Terminal Console** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Interactive VFS command execution |
| **File Manager** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Real EXT2 filesystem directory browsing and ops |
| **System Settings** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Multi-theme visual selection and persistent config |
| **System Monitor** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | Live process accounting from `SYS_PS` and uptime |
| **About ELSEA OS** | `src/user64/gui/desktop64.c` | Userspace (`desktop64.elf`) | 5th simultaneous window for architecture telemetry |
| **PID 1 Supervised Init** | `src/user64/init64.c` | Userspace (`init64.elf`) | Bounded restart policy (3 retries) and shell fallback |

---

## 3. Structural Isolation & Dual-Boot Integrity

1. **Ring 0 / Ring 3 Privilege Separation**:
   - The kernel physical framebuffer MMIO is never directly mapped into userspace.
   - Graphics presentation requires the validated `SYS_GFX_PRESENT` syscall.
   - All user buffer addresses undergo strict 4-level paging validation before row blitting.
2. **Dual-Boot Preservation**:
   - The 32-bit Legacy BIOS tree (`src/kernel.c`, `src/kheap.c`, `src/ata.c`, `src/ext2.c`) remains completely untouched.
   - 64-bit UEFI targets (`BOOTX64.EFI`, `kernel64.bin`, `desktop64.elf`, `uefi_disk.img`) compile under dedicated toolchain rules.

