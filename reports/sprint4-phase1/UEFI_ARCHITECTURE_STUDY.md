# ELSEA OS – UEFI Architecture & CPU Mode Transition Study
**Sprint 4, Phase 1: UEFI Boot Proof of Concept**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-uefi-architecture`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **ARCHITECTURAL EVALUATION COMPLETE**

---

## 1. Executive Summary

This architecture study evaluates the technical feasibility, trade-offs, and design patterns for introducing UEFI boot capabilities to ELSEA OS.

ELSEA OS 1.0.4 currently operates as a 32-bit x86 protected mode operating system booted via GRUB 2 on Legacy BIOS / CSM firmware. Modern x86-64 physical hardware (Intel 10th Gen Core through Intel Core Ultra Meteor Lake, AMD Zen 3+) has eliminated the Compatibility Support Module (CSM), operating exclusively in **UEFI Class 3 (Pure 64-bit UEFI)**.

To establish bare-metal bootability on modern systems, this study investigates three strategic architectural paths:
- **Approach A:** 64-bit UEFI Loader (`BOOTX64.EFI`) with CPU mode transition down to 32-bit protected mode kernel.
- **Approach B:** Full native x86-64 kernel migration (Long Mode, 64-bit paging, 64-bit userland).
- **Approach C:** Dual-boot modular architecture: Separate BIOS 32-bit and UEFI 64-bit boot engines sharing portable platform-independent kernel subsystems.

---

## 2. Comparative Architectural Analysis

```
+---------------------------------------------------------------------------------------------------+
|                                 ARCHITECTURAL APPROACH COMPARISON                                 |
+---------------------------+-----------------------------------+-----------------------------------+
| Feature                   | Approach A: UEFI x64 -> 32-bit    | Approach B: Native x86-64 Kernel  |
+---------------------------+-----------------------------------+-----------------------------------+
| Bootloader Architecture   | 64-bit PE32+ (BOOTX64.EFI)        | 64-bit PE32+ (BOOTX64.EFI)        |
| Kernel Architecture       | Existing 32-bit x86 ELF           | Native 64-bit ELF64               |
| CPU Mode Transition       | Long Mode -> 32-bit Compatibility | Stays in Long Mode (Ring 0 / 3)   |
| Addressable Memory Limit  | 3.5–4.0 GiB (32-bit physical)     | 16 EiB (48/57-bit physical)       |
| Paging Scheme             | 2-level 32-bit paging (CR0/CR4)   | 4-level or 5-level paging (PML4)  |
| Framebuffer Support       | GOP LFB mapped into 32-bit space  | GOP LFB mapped into high half     |
| Subsystem Portability     | 100% existing code preserved      | Requires pointer width conversion |
| Implementation Risk       | Fragile CPU mode trampoline       | Broad userland/libc updates       |
+---------------------------+-----------------------------------+-----------------------------------+
```

---

## 3. CPU Mode Transition Mechanics (Approach A)

When 64-bit UEFI firmware launches `BOOTX64.EFI`, the CPU is initialized in **64-bit Long Mode**:
- `CR0.PG = 1` (Paging enabled)
- `CR0.PE = 1` (Protected mode enabled)
- `CR4.PAE = 1` (Physical Address Extension active)
- `EFER.LME = 1` (Long Mode Enabled)
- `EFER.LMA = 1` (Long Mode Active)
- `CS` descriptor has `L=1` (64-bit code segment) and `D=0`
- 4-level identity-mapped page tables (PML4 loaded in `CR3`)

### 3.1 The 64-bit to 32-bit Downgrade Sequence
Transitioning from 64-bit Long Mode back to 32-bit Protected Mode without firmware assistance requires a multi-stage assembly trampoline:

```
[UEFI 64-bit Long Mode]
       │
       ▼  Step 1: Terminate UEFI Services (ExitBootServices)
       │
       ▼  Step 2: Load 32-bit GDT (Code segment: L=0, D=1, Limit=0xFFFFFFFF)
       │
       ▼  Step 3: Far Jump to 32-bit Compatibility Mode Segment
[32-bit Compatibility Mode]
       │
       ▼  Step 4: Disable Paging (Clear CR0.PG) -> CPU enters 32-bit Protected Mode
       │
       ▼  Step 5: Disable Long Mode in EFER (wrmsr 0xC0000080, clear EFER.LME)
       │
       ▼  Step 6: Disable PAE in CR4 (Clear CR4.PAE)
       │
       ▼  Step 7: Load 32-bit Page Directory (CR3 = page_directory)
       │
       ▼  Step 8: Re-enable Paging (Set CR0.PG)
[32-bit Protected Mode Kernel Entry]
```

### 3.2 Architectural Hazards of Approach A
1. **Physical Address Truncation:** On modern machines with > 4 GiB of RAM (e.g. host's 16 GiB), UEFI often allocates boot buffers, tables, and framebuffer allocations (such as high PCI BARs) above `0x100000000` (4 GiB). A 32-bit non-PAE kernel cannot address physical memory above 4 GiB without PAE re-architecture.
2. **Trampoline Instability:** Disabling paging while executing code requires that the trampoline code, GDT, and stack reside in strictly identity-mapped physical memory below 4 GiB. Any page fault during the non-paged window causes an immediate triple fault.
3. **Dead-End Architecture:** Maintaining a 32-bit kernel on 64-bit hardware prevents utilization of modern CPU capabilities, AVX vector registers, and 64-bit pointer address spaces.

---

## 4. Memory Map Ownership & Boot Information ABI

### 4.1 Memory Map Ownership Model
```
+-----------------------------------------------------------------------------------+
|                        MEMORY MAP TRANSITION PROTOCOL                             |
+-----------------------------------------------------------------------------------+
|  PHASE 1: UEFI Controlled                                                         |
|  - Firmware manages allocation via BootServices->AllocatePages/AllocatePool.      |
|  - System memory map is dynamic; timers and device discovery modify descriptors.  |
|                                                                                   |
|  PHASE 2: The ExitBootServices Boundary                                           |
|  - Loader queries GetMemoryMap to obtain MapKey and memory map descriptors.       |
|  - Loader calls ExitBootServices(ImageHandle, MapKey).                            |
|  - If MapKey changed, loader retries once.                                        |
|                                                                                   |
|  PHASE 3: Operating System Ownership                                              |
|  - Firmware relinquishes control; all timer interrupts and Boot Services cease.   |
|  - Memory marked EfiConventionalMemory, EfiBootServicesCode, and                  |
|    EfiBootServicesData becomes freely allocatable OS system RAM.                 |
|  - Memory marked EfiRuntimeServices* and EfiACPI* must be preserved.              |
+-----------------------------------------------------------------------------------+
```

### 4.2 Versioned Boot Information ABI (`elsea_uefi_boot_info_t`)
To insulate the operating system from firmware-specific structures, a versioned, portable boot information structure is defined:

| Field | Type | Description |
|---|---|---|
| `magic` | `uint32_t` | Identification signature: `0x454C5345` ("ELSE") |
| `version` | `uint32_t` | Protocol version: `1` |
| `flags` | `uint32_t` | Bitmask: GOP Active (`0x1`), MMap Valid (`0x2`), EBS Success (`0x4`) |
| `fb_base` | `uint64_t` | Physical 64-bit base address of linear video buffer |
| `fb_size` | `uint32_t` | Framebuffer size in bytes |
| `fb_width` | `uint32_t` | Horizontal resolution (e.g. 1280 or 1024) |
| `fb_height` | `uint32_t` | Vertical resolution (e.g. 800 or 768) |
| `fb_pitch` | `uint32_t` | Scanline stride in bytes |
| `fb_format` | `uint32_t` | Pixel format (PixelBlueGreenRedReserved8BitPerColor) |
| `mmap_addr` | `uint64_t` | Physical base address of preserved EFI memory descriptors |
| `mmap_size` | `uint32_t` | Total size of descriptor array in bytes |
| `mmap_desc_size`| `uint32_t`| Byte size of each descriptor (typically 48 bytes) |
| `mmap_desc_version`|`uint32_t`| Descriptor version (1) |
| `total_ram` | `uint64_t` | Sum of all detected physical RAM |
| `uefi_system_table`|`uint64_t`| Preserved pointer for ACPI/runtime services discovery |

---

## 5. Catalog of Portable & Reusable Subsystems

An audit of the ELSEA OS repository confirms that high-level subsystems are largely platform-neutral and can be directly shared across 32-bit BIOS and 64-bit UEFI kernels:

| Subsystem | Portability Status | Reuse Strategy |
|---|---|---|
| **VFS & Filesystem Layers** (`vfs.c`, `ext2.c`, `tar.c`) | **100% Portable** | Pure C logic; operates on block read/write abstractions. |
| **LVGL v8 Compositor & Widgets** | **100% Portable** | Requires only a 32-bit linear framebuffer base pointer and pitch. |
| **Font & Image Engines** (`stb_truetype.h`, `nanosvg.h`) | **100% Portable** | Freestanding software rasterizers with no hardware dependencies. |
| **C Library & String Routines** (`libc/`, `string.c`) | **100% Portable** | Architecture-neutral freestanding standard library routines. |
| **Storage Driver Abstraction** (`src/storage/`) | **90% Portable** | Core `storage_device_t` interface is portable; ATA/AHCI I/O backends vary. |
| **Paging & Context Switching** (`paging.c`, `context_switch.S`)| **Platform-Specific** | 32-bit two-level paging must have 64-bit 4-level counterpart. |
| **Boot & Low-Level Entry** (`boot.S`, `gdt.c`, `idt.c`) | **Platform-Specific** | BIOS uses 16/32-bit Real/Protected Mode; UEFI uses 64-bit Long Mode. |
