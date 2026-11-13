# ELSEA OS – Sprint 6 Phase 10: Resource Utilization & Bounds Report

## 1. Static and Dynamic Footprint

The ELSEA OS 64-bit networking subsystem is engineered for deterministic memory usage, strict static bounds, and low overhead in Long Mode.

### Static Memory Footprint

| Subsystem Component | Structure / Array | Maximum Entries | Byte Size per Entry | Total Subsystem Footprint |
| :--- | :--- | :--- | :--- | :--- |
| **e1000 Driver** | RX Circular Ring | 64 Descriptors | 16 bytes | 1,024 bytes (aligned to 4KB) |
| **e1000 Driver** | TX Circular Ring | 64 Descriptors | 16 bytes | 1,024 bytes (aligned to 4KB) |
| **e1000 Buffers** | DMA Packet Buffers | 128 Buffers | 2,048 bytes | 262,144 bytes (256 KB) |
| **ARP Subsystem** | ARP Cache Table | 16 Entries | 32 bytes | 512 bytes |
| **DNS Subsystem** | DNS Cache Entries | 16 Entries | 64 bytes | 1,024 bytes |
| **TCP Engine** | TCP Control Blocks (TCB) | 16 Connections | 256 bytes | 4,096 bytes |
| **TCP Buffers** | RX/TX Stream Windows | 16 x 2 Windows | 4,096 bytes | 131,072 bytes (128 KB) |
| **UDP Subsystem** | Packet Ring Buffers | 16 x 8 Buffers | 1,536 bytes | 196,608 bytes (192 KB) |
| **Socket Layer** | Global Socket Table | 32 Sockets | 64 bytes | 2,048 bytes |
| **Total Net Stack** | All Networking Layers | — | — | **~598 KB total static footprint** |

## 2. Kernel and Image Sizing

| Artifact | Architecture / Mode | File Size (Bytes) | Storage Location |
| :--- | :--- | :--- | :--- |
| `kernel64.bin` | x86-64 Long Mode Kernel | 278,732 bytes | `/kernel64.bin` |
| `BOOTX64.EFI` | UEFI Application (PE32+) | 1,594,388 bytes | `/EFI/BOOT/BOOTX64.EFI` |
| `initrd64.tar` | TAR Userspace Rootfs | 1,300,480 bytes | `/initrd64.tar` |
| `uefi_disk.img` | GPT/FAT32 Disk Image | 268,435,456 bytes (256 MB) | Staged Release Disk |
| `disk.img` | MBR/Ext2 BIOS Disk Image | 536,870,912 bytes (512 MB) | Staged Legacy Disk |

## 3. CPU and Interrupt Performance

- **Interrupt Moderation**: The e1000 driver services RX/TX events via interrupt moderation registers (`RADV`, `TADV`), reducing interrupt storms during sustained traffic.
- **Polling vs Event Wait**: Syscall `sys_poll()` uses non-blocking status queries with calibrated sleep intervals (10 ms time-slices) rather than busy-wait loops, preserving CPU cycles for user-space desktop applications.
- **LVGL Compositor Impact**: Network Manager background queries execute in $O(1)$ time, maintaining 60 FPS graphical rendering across all 6 open desktop windows.
