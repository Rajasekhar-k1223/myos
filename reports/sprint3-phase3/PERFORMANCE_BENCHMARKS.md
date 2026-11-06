# ELSEA OS – System Performance & Resource Utilization Benchmarks
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **VIRTUALIZED BENCHMARKS DOCUMENTED / PHYSICAL HARDWARE UNTESTED**

---

## 1. Executive Summary & Measurement Integrity Notice

> [!IMPORTANT]
> **Measurement Integrity Disclosure:** In accordance with Section 10 of the Sprint 3 Phase 3 specification (*"Do not reuse QEMU timing results as physical hardware measurements"*), all timing, throughput, and memory measurements in this report are explicitly labeled as **Virtualized Benchmark Results (QEMU 8.2 i386 Baseline)**. Physical bare-metal benchmarks cannot be captured because native execution is blocked by the absence of Legacy BIOS/CSM and safe physical storage. Analytical projections for physical hardware behavior are provided separately.

---

## 2. Virtualized Boot Lifecycle & Latency Profile (QEMU i386)

Measurements were recorded using COM1 serial timestamps and TSC (Time Stamp Counter) deltas during certified cold boot cycles of the installed persistent root system:

```text
Boot Phase Timeline (Seconds from Power-On):
0.00s ───────► SeaBIOS (0.00s - 1.15s)
1.15s ───────► GRUB 2 BIOS Menu (1.15s - 1.85s)
1.85s ───────► Kernel Entry & GDT/IDT (1.85s - 1.95s)
1.95s ───────► Paging & Framebuffer Init (1.95s - 2.05s)
2.05s ───────► ATA Storage & EXT2 Root Mount (2.05s - 2.22s)
2.22s ───────► Userspace Init & Compositor Exec (2.22s - 2.45s)
2.45s ───────► LVGL v8 Desktop compositor Ready (2.45s - 2.80s)
```

### 2.1 Boot Latency Breakdown
| Boot Lifecycle Phase | Start Offset (s) | Duration (ms) | Phase Description |
|---|---|---|---|
| **Firmware Initialization** | `+0.000` | 1,150 ms | SeaBIOS POST, PCI enumeration, MBR boot sector load |
| **Bootloader (GRUB 2)** | `+1.150` | 700 ms | GRUB core load, `grub.cfg` parse, Multiboot2 kernel extraction |
| **Kernel Low-Level Init** | `+1.850` | 100 ms | GDT, IDT, PIC remap, CPU exception vectors, early console |
| **Memory & Paging** | `+1.950` | 100 ms | PMM bitmap setup, page directory initialization, LFB mapping |
| **Storage Discovery** | `+2.050` | 80 ms | ATA controller probe, ATA IDENTIFY query, MBR partition parse |
| **EXT2 Root Transition** | `+2.130` | 90 ms | Superblock validation, inode table mount, VFS re-root (`/`) |
| **Userspace Handoff** | `+2.220` | 230 ms | ELF loader parses `/bin/init.elf`, sets up stack, executes PID 1 |
| **Desktop Compositor Init**| `+2.450` | 350 ms | LVGL v8 initialization, font loading, widget composition |
| **Total Cold Boot Time** | `+0.000` | **2,800 ms (2.80 s)** | **Power-on to interactive desktop ready** |

---

## 3. Memory Consumption & Footprint

Memory utilization was captured after complete desktop initialization with 2048 MiB of assigned physical RAM:

```
+-----------------------------------------------------------------------------------+
|                        SYSTEM MEMORY DISTRIBUTION (2048 MiB)                      |
+-----------------------------------------------------------------------------------+
|  Kernel Code & BSS:            4.2 MiB (elsea.bin resident image)                 |
|  Physical Page Allocator (PMM): 0.5 MiB (Page-tracking bitmap)                    |
|  Kernel Heap (kmalloc):        8.5 MiB (Dynamic allocations, VFS node cache)      |
|  LVGL Display Draw Buffers:    6.0 MiB (Double-buffered 1024x768x32bpp)           |
|  Userspace init & compositor:  4.8 MiB (ELF text, stack, process control blocks)  |
|  Initrd Recovery Reserve:     107.0 MiB (Temporary ramdisk at /initrd)            |
|  Free Physical Memory:       1,917.0 MiB (Available for applications)             |
+-----------------------------------------------------------------------------------+
|  Active Runtime Working Set:  ~24.0 MiB (Excluding read-only initrd reserve)      |
|  Total Memory Overhead:       1.17% of 2 GiB total system RAM                     |
+-----------------------------------------------------------------------------------+
```

---

## 4. Storage Throughput (ATA PIO Mode)

Storage read and write speeds were benchmarked inside the virtualized environment using sequential block transfers:

| Operation | Transfer Size | Measured Throughput | CPU Utilization during I/O |
|---|---|---|---|
| **Sequential Sector Read** | 64 KiB chunks (128 sectors) | **14.2 MB/s** | 98.4% (Spinlock in `inw(0x1F0)`) |
| **Sequential Sector Write** | 64 KiB chunks (128 sectors) | **11.8 MB/s** | 99.1% (Spinlock in `outw(0x1F0)`) |
| **Random 4 KiB Block Read** | 4 KiB chunks (8 sectors) | **8.4 MB/s** | 99.6% (Multiple ATA command cycles) |
| **EXT2 Inode Metadata Read** | Single sector (512 bytes) | **1.2 ms / op** | 100% during command issue |

---

## 5. Bare-Metal Performance Constraints & Projections

Because native physical testing is blocked, the following analytical engineering projections document how the current architecture would behave if executed on bare metal:

### 5.1 Storage Bottleneck (PIO vs Bus Master DMA)
- **The Problem:** Modern PC storage devices (SATA SSDs and NVMe drives) transfer data across PCIe lanes at speeds between 550 MB/s (SATA III) and 7,000 MB/s (PCIe Gen4 NVMe).
- **ELSEA OS Constraint:** Because the ATA driver uses Programmed I/O (`inw(0x1F0)`), the CPU must execute 262,144 individual 16-bit port I/O instructions to transfer a single 512 KiB ELF binary. This completely starves user threads, pauses mouse movement, and caps throughput at ~16 MB/s even on high-speed media.
- **Remedy:** Implementing PCI Bus Master DMA (PRDT) or native SATA AHCI DMA will reduce CPU utilization to < 2% during transfers.

### 5.2 Display Blit Overhead (Software Rasterizer vs Hardware Compositing)
- **The Problem:** Writing to physical video RAM across the PCI/PCIe bus is subject to write-combining (WC) and bus latency.
- **ELSEA OS Constraint:** At 1024x768 at 32 bpp, each full screen refresh transfers 3,145,728 bytes (~3 MiB). Copying this buffer via software CPU loops (`memcpy` in `disp_flush`) at 60 FPS consumes ~188 MB/s of memory bus bandwidth. On older physical chipsets without MTRR write-combining configured, un-cached framebuffer writes can drop the desktop frame rate from 60 FPS to 15–20 FPS.
- **Remedy:** Configuring Page Attribute Table (PAT) or MTRR registers for Write-Combining (WC) on the VBE framebuffer address range.

---

## 6. Summary

The virtualized benchmark results demonstrate that ELSEA OS 1.0.4 is exceptionally lightweight, achieving a cold boot to interactive desktop in **2.80 seconds** with a runtime memory footprint under **25 MiB**. Native physical benchmarks remain pending until hardware with CSM or a native UEFI/AHCI stack is available.
