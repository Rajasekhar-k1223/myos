# ELSEA OS – Native x86-64 Kernel Architecture
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Architectural Specification & Implementation Certification**
**Branch: `feature/elsea-x86_64-kernel-foundation`**
**Status: Certified / Implementation Complete**

---

## 1. Executive Summary

In Sprint 4 Phase 1, an architectural decision was formally approved: **Option C (Modular Dual-Boot Architecture)**. Option C establishes a dual-boot foundation where the certified 32-bit protected-mode Legacy BIOS build (`release/elsea-os-rc1`) is maintained with zero regressions, while a clean, native 64-bit kernel architecture is constructed for modern UEFI Class 3 platforms.

This report documents the architectural design, directory hierarchy, memory layout, and execution model of the newly implemented **ELSEA OS 64-bit Native Kernel Foundation** booted directly through UEFI Boot Services via `BOOTX64.EFI`.

---

## 2. Directory Hierarchy & Source Organization

To cleanly isolate architecture-specific code from portable subsystems without introducing compilation conflicts or macro sprawl, the repository structure has been modularized:

```
/home/ubuntu/myos/
├── src/
│   ├── arch/
│   │   └── x86_64/
│   │       ├── boot/
│   │       │   ├── entry.S          # 64-bit assembly entry (_start64), stack setup, EFER verification
│   │       │   └── linker64.ld      # ELF64 kernel linker script (16 MiB physical base)
│   │       ├── cpu/
│   │       │   ├── cpu64.h / .c     # CPU control registers (CR0, CR4, EFER, x87 FPU, SSE setup)
│   │       │   ├── cpuid64.h / .c   # CPUID feature detection (vendor, family, SSE, AVX, NX, LM)
│   │       │   └── gdt64.h / .c     # 64-bit GDT, Task State Segment (TSS64), IST1 stack allocation
│   │       ├── drivers/
│   │       │   ├── serial64.h / .c  # COM1 UART 115200 8N1 telemetry driver
│   │       │   └── fbconsole64.h/.c # GOP linear framebuffer console with Terminus 8x16 font
│   │       ├── interrupts/
│   │       │   ├── idt64.h / .c     # 64-bit IDT descriptor, 256 gates, exception dispatch table
│   │       │   ├── isr64.S          # 64-bit ISR assembly stubs with error code handling & register push
│   │       │   └── exceptions64.c   # ISR dispatcher, register frame dumps, fault recovery
│   │       ├── kernel/
│   │       │   ├── kmain64.c        # 64-bit kernel initialization sequence and integration test suite
│   │       │   ├── panic64.h / .c   # Panic handler with register state dumping and CPU halt
│   │       │   └── string64.c       # Freestanding 64-bit memory and string primitives
│   │       └── memory/
│   │           ├── pmm64.h / .c     # UEFI memory map parser, physical bitmap frame allocator
│   │           └── vmm64.h / .c     # 4-level paging (PML4, PDPT, PD, PT), 4 GiB identity & higher-half
│   ├── shared/
│   │   ├── boot_info.h              # Stabilized ELSEA UEFI Boot ABI v2 (`elsea_uefi_boot_info_t`)
│   │   └── types64.h                # Standard freestanding 64-bit types (uint64_t, bool, PAGE_SIZE)
│   └── uefi/
│       ├── efi_types.h              # Freestanding UEFI 2.70 data types and protocol definitions
│       ├── kernel_payload.S         # Embedded 64-bit kernel binary payload
│       ├── main.c                   # BOOTX64.EFI application logic (GOP, mmap, EBS, handoff)
│       └── uefi.ld                  # PE32+ link script with mandatory EDK II .reloc section
```

---

## 3. Linker Memory Layout

The 64-bit kernel is compiled as a freestanding ELF64 executable (`kernel64.elf`) and translated via `objcopy -O binary` into flat machine code (`kernel64.bin`).

### Physical Address Map:
- **Load Address:** `0x01000000` (16 MiB boundary).
- **Rationale:** The first 1 MiB is reserved for real-mode BIOS compatibility vectors and EBDA; 1 MiB to 16 MiB may contain firmware-allocated buffers or DMA zones. Placing the kernel at 16 MiB guarantees a contiguous conventional RAM region on all UEFI-compliant systems.
- **Section Layout:**
  - `.text.boot`: First 4 KiB aligned page containing `_start64`.
  - `.text`: Core executable code.
  - `.rodata`: Read-only constants, font glyph bitmaps, exception string tables.
  - `.data`: Initialized global structures (GDT64, TSS64, IDT64 pointers).
  - `.bss`: Zero-initialized data, including a 64 KiB dedicated early kernel stack (`stack_bottom` to `stack_top`).

```
0x01000000 +------------------------------------+ _kernel_start / _start64
           | .text.boot (Entry Point)           |
           | .text (Kernel Execution Code)      |
0x01004000 +------------------------------------+
           | .rodata (Terminus Font, Strings)   |
0x01008000 +------------------------------------+
           | .data (GDT64, TSS, IDT Pointers)   |
0x01009000 +------------------------------------+
           | .bss (PMM bitmap, Early 64KB Stack)|
0x01019000 +------------------------------------+ _kernel_end
```

---

## 4. Kernel Entry & CPU Execution State

Execution transfers directly from `BOOTX64.EFI` to `_start64` after `ExitBootServices` succeeds:

1. **Firmware State on Entry:**
   - CPU Mode: x86-64 Long Mode (64-bit).
   - Interrupts: Disabled (`CLI`).
   - Paging: Active (firmware 4-level page tables identity-mapping physical RAM).
   - Memory ABI: Pointer to `elsea_uefi_boot_info_t` passed in register `RDI`.

2. **Assembly Bootstrap (`entry.S`):**
   - **Interrupt State:** Re-asserts `cli` and `cld`.
   - **Stack Pointer:** Loads `RSP` with `stack_top` (`0x01017000`), aligned to 16 bytes per AMD64 ABI.
   - **Hardware Validation:** Reads `IA32_EFER` MSR (`0xC0000080`) and checks bit 10 (`LMA - Long Mode Active`). If not active, emits error to COM1 (`0x3F8`) and halts.
   - **FPU & SSE Activation:**
     - Enables `CR4.OSFXSR` (bit 9) and `CR4.OSXMMEXCPT` (bit 10).
     - Clears `CR0.EM` (bit 2) and sets `CR0.MP` (bit 1).
   - **Handoff:** Passes `RDI` (`&boot_info`) to `kmain64(boot_info)`.

---

## 5. Kernel Initialization Lifecycle

The native 64-bit kernel proceeds through a strictly ordered boot sequence:

```mermaid
flowchart TD
    A["BOOTX64.EFI Entry"] --> B["GOP Framebuffer Discovery"]
    B --> C["Query UEFI Memory Map"]
    C --> D["ExitBootServices (EBS)"]
    D --> E["Jump to _start64 (16 MiB)"]
    E --> F["Hardware EFER Check & Stack Setup"]
    F --> G["kmain64 Entry Point"]
    G --> H["Serial Telemetry Initialized (COM1 115200 8N1)"]
    H --> I["Validate Boot Info ABI v2 (Magic 0x454C5345)"]
    I --> J["Load 64-bit GDT & TSS (IST1 Double Fault Stack)"]
    J --> K["Load 64-bit IDT (256 Gates & Exception Handlers)"]
    K --> L["CPUID Validation (Vendor, SSE, NX, Long Mode)"]
    L --> M["PMM64: Parse UEFI Descriptors & Init Frame Allocator"]
    M --> N["VMM64: Build 4-Level Paging & Switch CR3"]
    N --> O["FBConsole64: Initialize GOP Terminus Console"]
    O --> P["Execute Diagnostic Self-Tests (Tests B through J)"]
    P --> Q["Kernel Steady State / Halt"]
```

Every stage logs detailed status to COM1 UART serial (`0x3F8`) and GOP linear framebuffer (`0x80000000`).

