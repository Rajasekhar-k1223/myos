# ELSEA OS – Hardware Compatibility Matrix (RC-1)

---

## 1. Compatibility Overview

This matrix clearly distinguishes between environments that have been tested and verified in QEMU virtualized hardware versus physical hardware testing.

---

## 2. Hardware Subsystem Matrix

| Subsystem | Device Specification | Tested in QEMU | Tested on Physical HW | Status / Notes |
|---|---|:---:|:---:|---|
| **CPU Architecture** | x86 32-bit Protected Mode | **YES** | Planned (Sprint 3) | Full 32-bit paging and GDT/IDT operational |
| **Firmware / Boot** | Legacy BIOS (MBR i386-pc) | **YES** | Planned (Sprint 3) | SeaBIOS certified; GRUB stage 1 + core.img |
| **Firmware / Boot** | UEFI (64-bit / 32-bit) | No | No | **UNSUPPORTED** in RC-1 |
| **Storage: ATA/IDE** | Primary/Secondary PIO | **YES** | Planned (Sprint 3) | ATA PIO read/write/flush (`0xE7`) verified |
| **Storage: SATA/AHCI**| AHCI 1.0+ HBA Controller | **YES** | Planned (Sprint 3) | H2D FIS command dispatch verified |
| **Storage: NVMe** | NVMe 1.0+ PCI Controller | **YES** | Planned (Sprint 3) | SQ/CQ doorbells and flush opcode verified |
| **Display / Video** | VESA VBE 2.0+ Linear FB | **YES** | Planned (Sprint 3) | 1024 $\times$ 768 $\times$ 32 bpp linear GOP/VBE |
| **Input Devices** | PS/2 Keyboard (IRQ 1) | **YES** | Planned (Sprint 3) | Verified responsive |
| **Input Devices** | PS/2 Mouse (IRQ 12) | **YES** | Planned (Sprint 3) | Relative motion and button states verified |
| **Audio Controller** | Sound Blaster 16 (SB16) | **YES** | Planned (Sprint 3) | DSP reset and sample streaming verified |
| **Audio Controller** | Intel AC'97 Controller | **YES** | Planned (Sprint 3) | Secondary audio fallback verified |
| **Network Interface**| Realtek RTL8139 PCI | **YES** | Planned (Sprint 3) | Packet TX/RX rings operational |
| **Partition Tables** | MBR (Master Boot Record) | **YES** | Planned (Sprint 3) | 1 MiB alignment; 32-bit LBA space verified |
| **Partition Tables** | GPT (GUID Partition Table)| No | No | **UNSUPPORTED** (safely rejected) |
| **Filesystems** | EXT2 (Clean, Revision 1) | **YES** | Planned (Sprint 3) | Native formatter and mount certified |

