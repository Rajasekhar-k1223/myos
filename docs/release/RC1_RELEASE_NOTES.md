# ELSEA OS – Release Candidate 1 (RC-1) Release Notes

**Release Version:** ELSEA OS 1.0.4 RC-1  
**Release Date:** November 5, 2026  
**Architecture:** x86 32-bit Protected Mode (i386-pc BIOS)  
**Target Medium:** Compact Live Installer ISO (116 MiB) & Raw Disk (512+ MiB)

---

## 1. Release Overview

ELSEA OS Release Candidate 1 (RC-1) marks the milestone delivery of the complete operating system graphical installer, storage abstraction engine, native EXT2 filesystem formatter, and GRUB BIOS bootloader integration.

RC-1 represents the transition from development sprints into a hardened, reproducible release candidate suitable for testing across legacy BIOS virtual machines and x86 hardware test benches.

---

## 2. Key Highlights

- **Compact Installation Media**: Optimized from 2.0 GiB to **116 MiB** by removing synthetic zero-padding, preserving 100% of driver modules, assets, fonts, and userland applications.
- **20-Screen LVGL v8 Installer**: Retained-mode graphical installer providing end-to-end setup across language, keyboard, disk partitioning, application packages, user accounts, desktop themes, AI configuration, privacy settings, and two-level authorization.
- **Unified Block Storage Abstraction**: Integrated driver support for ATA PIO (`/dev/sda`), AHCI SATA (`/dev/sdb`), and NVMe (`/dev/nvme0n1`) with durable hardware cache flushing (`0xE7` and Opcode `0x00`).
- **Native EXT2 Formatter**: Custom-built freestanding filesystem formatter with 1KB block sizing, 64 block groups, 32,768 inodes, sparse superblocks, bitmap padding, and Inode 2 root directory initialization. Verified clean with host `fsck.ext2` (Exit Code 0).
- **Autonomous Direct-Disk Boot**: Successfully installs GRUB Stage 1 MBR code and post-MBR gap core image (sectors 1..303). Target disks boot autonomously without installation media attached.
- **GOP/VBE Linear Framebuffer**: Full 1024 $\times$ 768 $\times$ 32 bpp truecolor desktop environment with double-buffered rendering and composite window management.
- **Dual Filesystem Architecture**: Fast, protected read-only RAM disk (`initrd.tar`) mounted at `/`, with persistent target partition mounted at `/mnt/ext2` for user files and system configurations.

---

## 3. What's Included in RC-1

- **Core Executables (`/bin/`)**:
  - `init.elf`: System init supervisor.
  - `compositor.elf`: Graphical window server and compositor.
  - `terminal.elf`: TrueType-rendered GUI terminal emulator.
  - `cat.elf`, `ls.elf`, `echo.elf`, `audio.elf`: POSIX core utilities.
- **System Configurations (`/etc/`)**:
  - `/etc/fstab`: Filesystem mount definitions.
  - `/etc/hostname`: Default system identity (`elseaos`).
  - `/etc/elsea.conf`: Core operating parameters.
- **Bootloader Configurations (`/boot/grub/`)**:
  - `/boot/grub/grub.cfg`: Multiboot2 entry point with automated video mode retention.

---

## 4. Known Limitations

- **Boot Protocol**: Legacy BIOS boot only; UEFI GOP and ESP FAT32 partitions are not supported in this release.
- **Partition Table Scheme**: Standard DOS MBR partition tables ($\le 2.2 \text{ TB}$); GPT disks are rejected safely.
- **Architecture**: 32-bit x86 protected mode (`i386`).

