# ELSEA OS – 64-Bit Physical Memory Manager (PMM64)
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Memory Management Subsystem Report**
**File Reference: `src/arch/x86_64/memory/pmm64.c`**
**Status: Certified / Implemented**

---

## 1. Executive Summary

In UEFI systems, the operating system does not query BIOS `INT 15h, AX=E820h`. Instead, physical memory topology is communicated via an array of `EFI_MEMORY_DESCRIPTOR` structures gathered prior to `ExitBootServices`.

This report documents the architecture and implementation of the **ELSEA OS 64-bit Physical Memory Manager (PMM64)**. PMM64 parses the UEFI memory map, reclaims obsolete boot services memory, protects firmware runtime reservations, maps the physical frame bitmap, and provides single- and multi-frame 4 KiB allocation routines.

---

## 2. UEFI Memory Descriptor Types & Reclamation Architecture

The UEFI 2.70 specification categorizes physical memory into 15 distinct descriptor types. ELSEA OS implements strict classification and reclamation policies:

| EFI Memory Type | Value | PMM64 Handling Policy | Reclamation Status |
|---|---|---|:---:|
| `EfiConventionalMemory` | `7` | Added to free frame allocator pool | **Immediately Available** |
| `EfiBootServicesCode` | `3` | Reclaimed for general OS page allocation | **Reclaimed** |
| `EfiBootServicesData` | `4` | Reclaimed for general OS page allocation | **Reclaimed** |
| `EfiLoaderCode` | `1` | Contains `BOOTX64.EFI`; reclaimed after boot | **Reclaimed** |
| `EfiLoaderData` | `2` | Bootloader heap; reclaimed after boot | **Reclaimed** |
| `EfiRuntimeServicesCode` | `5` | Firmware code for runtime calls; protected | **Permanent Reservation** |
| `EfiRuntimeServicesData` | `6` | Firmware runtime data; protected | **Permanent Reservation** |
| `EfiACPIReclaimMemory` | `9` | ACPI tables; preserved until ACPI parsed | **Reserved** |
| `EfiACPIMemoryNVS` | `10` | Non-volatile ACPI firmware memory; protected | **Permanent Reservation** |
| `EfiMemoryMappedIO` | `11` | PCI MMIO address spaces; unmanaged | **Excluded from RAM** |
| `EfiReservedMemoryType` | `0` | Defective or vendor-reserved memory; protected | **Permanent Reservation** |

---

## 3. Bitmap Allocator Design

PMM64 manages physical memory at 4 KiB page frame granularity (`PAGE_SIZE = 4096`).
- **Bitmap Representation:** 1 bit represents 1 physical 4 KiB frame (1 = allocated/reserved, 0 = free).
- **Storage:** The frame bitmap is allocated at a statically reserved region within the kernel `.bss` section, capable of tracking up to 131,072 frames (512 MiB of physical RAM) during early bootstrap, expandable to 64-bit address spaces.
- **Physical Region Tracking:**
  - `g_pmm.total_system_ram`: Sum of all reported memory descriptor bytes (12,415 MiB).
  - `g_pmm.conventional_ram`: Pure conventional memory (79 MiB).
  - `g_pmm.reclaimable_ram`: Boot services memory reclaimed by OS (41 MiB).
  - `g_pmm.free_frames`: Total 4 KiB frames available for allocation (30,756 frames = 120 MiB).
  - `g_pmm.reserved_frames`: Total 4 KiB frames protected (1,744 frames = 6.8 MiB).

---

## 4. Hardware Reservations & Guard Zones

To prevent the allocator from handing out critical structures, the following ranges are protected during bitmap population:

1. **Low 1 MiB (`0x00000000` – `0x00100000`):** Contains the real-mode IVT, BIOS data area, SMP trampolines, and EBDA. Fully reserved.
2. **Kernel Binary Space (`0x01000000` – `_kernel_end`):** The 64-bit kernel code, rodata, data, and bss sections (~108 KiB at 16 MiB). Marked as reserved.
3. **GOP Linear Framebuffer (`0x80000000` – `0x803E8000`):** 4000 KiB physical display aperture. Marked as reserved.
4. **Boot Info Structure:** The physical memory housing `elsea_uefi_boot_info_t` (`0x06042820`). Marked as reserved.

---

## 5. Physical Frame Allocation API

PMM64 provides four core allocation functions:

- `uint64_t pmm64_alloc_frame(void)`: Scans the bitmap for the first 0-bit, marks it 1, decrements free frame count, and returns the physical base address (`frame_idx * 4096`).
- `uint64_t pmm64_alloc_frames(size_t count)`: Finds a contiguous sequence of `count` free bits, marks them 1, and returns the contiguous physical address base.
- `void pmm64_free_frame(uint64_t phys_addr)`: Clears the bit for `phys_addr / 4096` and increments free frame count.
- `void pmm64_free_frames(uint64_t phys_addr, size_t count)`: Clears `count` contiguous bits starting at `phys_addr`.

---

## 6. Verification & Test Results (Tests E & F)

During the boot test run, PMM64 executed without errors:

```
[TEST-E] Parsing UEFI memory map with PMM64...
[PMM] Initialized frame allocator: 30756 free frames (120 MiB), 1744 reserved frames

=======================================================
      ELSEA OS Physical Memory Manager (PMM64)         
=======================================================
  Total System RAM:     12415 MiB
  Conventional RAM:     79 MiB
  Reclaimable Boot RAM: 41 MiB
  Reserved Firmware RAM:12294 MiB
  PCI MMIO Address Space:0 MiB
  GOP Framebuffer Res:  4000 KiB
  Kernel Image Res:     108 KiB
  Total Tracked Frames: 32500 (Highest: 0x0x0000000007EF4000)
  Free Frames Available:30756 (120 MiB)
  Reserved Frames:      1744 (6 MiB)
=======================================================
[TEST-F] Testing physical page frame allocator...
[TEST-F] Allocated single frames: 0x0x0000000000100000, 0x0x0000000000101000
[TEST-F] Allocated 4 contiguous frames: 0x0x0000000000102000
[TEST-F] Memory read/write integrity verified
[TEST-F] PASSED: Physical page allocation, integrity, and release verified
```

Memory read/write patterns (`0xAA55AA55AA55AA55`) written to allocated physical frames were verified bit-exact and subsequently released back to the free frame pool.

