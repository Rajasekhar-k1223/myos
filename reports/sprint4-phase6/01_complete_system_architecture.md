# ELSEA OS – Complete System Architecture Audit (Sprint 4 Phase 6)

## 1. Executive Architecture Overview

ELSEA OS has established a **Modular Dual-Boot Architecture** delivering two independent, fully functional boot paths:
1. **UEFI x86-64 Long-Mode Environment**: Native 64-bit operating system utilizing UEFI firmware, GOP graphics, 4-level PML4 paging, Ring 3 ELF64 userspace, persistent EXT2 root filesystem, and LVGL v8.3.11 graphical compositor.
2. **Legacy BIOS i386 Protected-Mode Environment**: Certified 32-bit protected-mode operating system utilizing GRUB 2 BIOS, Multiboot2, 2-level x86 paging, Ring 3 ELF32 userspace, persistent EXT2 root filesystem, and native window compositor.

Both architectures share design patterns, filesystem formats (EXT2), and configuration schemas while maintaining strictly segregated toolchains, binaries, and kernel services to prevent cross-contamination.

```
                      ┌─────────────────────────────────────────┐
                      │            Target Machine Host          │
                      └────────────────────┬────────────────────┘
                                           │
                     ┌─────────────────────┴─────────────────────┐
                     ▼                                           ▼
          [UEFI Firmware (OVMF)]                      [Legacy BIOS / CSM]
                     │                                           │
              [BOOTX64.EFI]                                 [GRUB BIOS]
                     │                                           │
         [x86-64 Long Mode Kernel]                   [i386 Protected Mode Kernel]
         (kernel64.bin / ELF64)                      (elsea.bin / Multiboot2)
                     │                                           │
        ┌────────────┴────────────┐                 ┌────────────┴────────────┐
        ▼                         ▼                 ▼                         ▼
   [PMM64 / VMM64]          [Storage/VFS]      [PMM32 / Paging]          [Storage/VFS]
(4-Level PML4, HHDM)       (ATA PIO, EXT2)     (2-Level Paging)         (ATA PIO, EXT2)
        │                         │                 │                         │
        └────────────┬────────────┘                 └────────────┬────────────┘
                     │                                           │
         [Ring 3 ELF64 Userspace]                    [Ring 3 ELF32 Userspace]
         ├── PID 1: /bin/init64.elf                  ├── PID 1: /bin/init.elf
         ├── Supervisor Restart Loop                 ├── Shell / Utilities
         ├── LVGL v8.3.11 Desktop Compositor         └── Native Desktop Compositor
         └── 5 Native x86-64 Applications
```

---

## 2. Boot and Firmware Subsystem Audit

### 2.1 UEFI Bootloader (`BOOTX64.EFI`)
- **Source**: `src/uefi/main.c`, `src/uefi/uefi.ld`, `src/uefi/efi_types.h`.
- **Firmware Services**: Discovers EFI System Table, ConOut, ConIn, BootServices, RuntimeServices.
- **GOP Initialization**: Discovers `EFI_GRAPHICS_OUTPUT_PROTOCOL`, queries native modes, selects standard high-definition display resolution (1280x800x32 bpp, 16:10 aspect ratio), records framebuffer physical base and pitch.
- **Memory Map**: Calls `GetMemoryMap()` to enumerate conventional RAM, ACPI reclaim, MMIO, and reserved regions; computes total physical capacity.
- **Kernel Payload**: Embedded or file-loaded `kernel64.bin` placed at physical address `0x100000` (1 MiB).
- **Initrd Payload**: Loaded into contiguous physical memory (`0x02000000`).
- **Handoff ABI**: Populates `boot_info64_t` (`src/shared/boot_info.h`), calls `ExitBootServices()`, and jumps to 64-bit kernel entry point with RDI = `&boot_info64`.

### 2.2 BIOS Bootloader (GRUB Multiboot2)
- **Source**: `src/boot.S`, `isodir/boot/grub/grub.cfg`.
- **Handoff ABI**: Multiboot2 specification, passes EAX magic `0x36d76289` and EBX pointing to Multiboot2 information structure (memory map, VBE/GOP framebuffer tags, module tags).

---

## 3. Kernel Subsystem Audit

| Kernel Subsystem | x86-64 UEFI Implementation | i386 BIOS Implementation | Integration Status |
| :--- | :--- | :--- | :--- |
| **CPU Setup** | `src/arch/x86_64/cpu/gdt64.c`, `tss64.c` | `src/gdt.c`, `src/tss.c` | Fully Segregated & Validated |
| **Interrupts** | `src/arch/x86_64/interrupts/idt64.c`, `pic64.c`, `pit64.c`, `exceptions64.c`, `isr64.S` | `src/idt.c`, `src/pit.c` | Independent IDT vectors, PIC 0x20..0x2F |
| **Physical Memory**| `src/arch/x86_64/memory/pmm64.c` (UEFI memory map frame bitmap) | `src/pmm.c` (Multiboot mmap bitmap) | Independent Allocators |
| **Virtual Memory** | `src/arch/x86_64/memory/vmm64.c` (4-level PML4, HHDM `0xFFFF800000000000ULL`) | `src/paging.c` (2-level 4KB/4MB paging) | Independent Address Spaces |
| **Kernel Heap** | `src/arch/x86_64/memory/kheap64.c` (higher-half buddy/slab) | `src/kheap.c` (32-bit kmalloc heap) | Independent Heaps |
| **Multitasking** | `src/arch/x86_64/kernel/process64.c`, `scheduler64.c` | `src/task.c` | Preemptive Round-Robin |
| **Syscalls** | `src/arch/x86_64/kernel/syscall64.c` (`int 0x80`, 64-bit register ABI) | `src/syscall.c` (`int 0x80`, 32-bit register ABI) | Hardened & Independent |

---

## 4. Storage & Filesystem Subsystem Audit

1. **Storage Controller**:
   - Primary storage driver is ATA PIO mode (`src/arch/x86_64/storage/ata64.c` and `src/storage/storage_ata.c`).
   - Probes Primary IDE bus (Master IO ports `0x1F0..0x1F7`).
   - Supports 28-bit / 48-bit LBA sector addressing.
2. **Partition Tables**:
   - MBR and GPT partition parsing.
   - Boot partition: EFI System Partition (FAT32, GUID `C12A7328-F81F-11D2-BA4B-00A0C93EC93B`).
   - Persistent partition: Linux filesystem (EXT2, GUID `0FC63102-686E-4444-A442-A40EABF692E6` / MBR type `0x83`).
3. **EXT2 Filesystem**:
   - `src/shared/ext2/ext2_64.c` and `src/ext2.c`.
   - Block size: 1024 bytes, 32768 inodes, 64 block groups.
   - Supports direct, single-indirect, and double-indirect block allocation.
4. **VFS & Rootfs Pivot**:
   - Boots with initial root mounted on initrd RAM disk (`/initrd`).
   - Discovers persistent partition on `/dev/sda1`.
   - Validates persistent root hierarchy (`/bin`, `/sbin`, `/etc`, `/var`, `/home`).
   - Atomically transitions root mount `/` to persistent EXT2 while preserving `/initrd` as an emergency rescue environment.

---

## 5. Userspace, Graphics & Desktop Audit

1. **Process Management**:
   - Kernel spawns `/sbin/init.elf` or `/bin/init64.elf` as PID 1.
   - PID 1 acts as system supervisor, managing crash counters and fallback rescue shells.
2. **Graphics Subsystem**:
   - Framebuffer ownership is held by the kernel (`0xFFFF8000FD000000ULL`).
   - Userspace requests surface presentation via `SYS_GFX_PRESENT` (Syscall 32).
   - Upfront validation enforces user memory boundary checks (`vmm64_check_user_access`), coordinate overflow bounds, single-surface size limits ($\le 32$ MiB), and scanline pitch consistency.
3. **Desktop Environment**:
   - Desktop process (`desktop64.elf`) links against embedded LVGL v8.3.11.
   - Supports 5 simultaneous interactive windows:
     - Terminal (interactive VFS shell).
     - File Manager (directory browsing, preview, file creation/deletion).
     - Settings (live theme switching & persistence to `/etc/elsea/desktop.conf`).
     - System Monitor (live process querying via `SYS_PS`, CPU/RAM statistics).
     - About ELSEA OS (architecture overview).

---

## 6. Audit Conclusion & Gaps Identified
- **No Duplicate Subsystems**: 32-bit and 64-bit trees cleanly separate architecture-specific low-level code (assembly, paging, context switches) while sharing file formats and protocol structures in `src/shared/`.
- **Zero Cross-Linking**: 32-bit binaries (`-m32`) and 64-bit binaries (`-m64`) are built in independent stages with dedicated linker scripts (`src/linker.ld` vs `src/user64/user64.ld` and `src/uefi/uefi.ld`).
- **Integration Readiness**: The architecture is fully unified and ready for release packaging and dual-boot performance profiling.

