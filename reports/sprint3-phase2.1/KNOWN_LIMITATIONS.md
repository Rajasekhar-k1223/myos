# ELSEA OS – Sprint 3, Phase 2.1: Known Limitations & Technical Boundaries
**Document:** Architectural Limitations, Hardware Boundaries & Engineering Scope  
**Branch:** `feature/elsea-persistent-root`  
**Date:** 2026-11-06  
**Status:** Certified Engineering Documentation  

---

## 1. System Scope & Technical Terminology

To maintain technical integrity and ensure documentation accuracy across release engineering deliverables, the following definitions clarify the current scope of ELSEA OS 1.0.5 (Sprint 3 Phase 2.1):

1. **Boot Firmware Architecture:**
   - **Implemented & Certified:** 32-bit x86 Protected Mode booting via **Legacy BIOS / CSM** using GNU GRUB 2.06 i386-pc MBR bootstrap.
   - **Not Implemented / Scope Limit:** Native 64-bit UEFI firmware and GPT system partitions are not implemented in this phase. UEFI GOP is not native; the display engine utilizes the BIOS VBE linear 32bpp framebuffer configured by GRUB and handed off via the Multiboot2 framebuffer tag.
2. **Storage Driver Subsystem:**
   - **Implemented & Certified:** Unified storage abstraction supporting ATA IDE (primary/secondary channels), AHCI SATA discovery, and NVMe controller discovery.
   - **Transfer Protocol Limitation:** The ATA storage driver operates in **Programmed I/O (PIO)** mode using legacy I/O ports (`0x1F0`..`0x1F7`). Bus-master DMA and AHCI Command List Queuing (NCQ) are deferred to Sprint 4 performance optimizations. Disk throughput is bounded at ~5 MB/s.
3. **Filesystem Architecture:**
   - **Implemented & Certified:** Native EXT2 filesystem (Revision 1, Dynamic Inode Size, 1024-byte blocks, 32,768 inodes, 64 block groups). Supports atomic file creation, truncation, deletion, directory insertion/removal, and sparse backup superblocks.
   - **No Journaling Support:** This system implements EXT2, **not EXT3 or EXT4**. There is no journaling block device (JBD), and no transaction journal replay occurs upon startup. Filesystem consistency depends on synchronous metadata block writes, in-memory descriptor tracking, and hardware cache flushes (`ext2_sync()`). While Test G proved that clean atomic writes prevent structural corruption upon power cut, uncommitted in-flight application writes during an abrupt power loss will be lost.
4. **Partition Table Scheme:**
   - **Implemented & Certified:** Master Boot Record (MBR) partition tables. Booting is strictly validated against primary partition 1 (start LBA 2048, type `0x83`).
   - **GPT Handling:** GPT partition tables are inspected read-only to detect protective MBR headers (`0xEE`). GPT installations are rejected with a clear diagnostic message.
5. **Userspace Init & Compositor:**
   - **Implemented & Certified:** Custom Ring 3 init daemon (`/bin/init.elf`, PID 1) loaded as an ELF32 executable linked against `/lib/libc.so`, spawning an IPC message queue and starting the LVGL v8 display server.
   - **Distinction:** The init daemon is a lightweight system initialization manager tailored for ELSEA OS; it does not implement full systemd unit dependency resolution or cgroups.
6. **Virtualization vs Physical Hardware Validation:**
   - **Validation Environment:** All tests (Boots 1..10, storage test suite, failure-injection tests A..H, `e2fsck` audits) were conducted and certified under **QEMU 8.2+ (`qemu-system-i386`)**.
   - **Physical Hardware Status:** Physical bare-metal hardware compatibility across varied BIOS vendors and IDE/SATA chipsets remains an ongoing validation objective scheduled for Sprint 3 Phase 3.

---

## 2. Subsystem Maturity Classification Matrix

| Subsystem / Capability | Classification | Detailed Technical Status |
| :--- | :--- | :--- |
| **MBR Partition Table Parser** | **Certified** | Validated against boundary overflows, overlapping partitions, and non-Linux type codes. |
| **EXT2 Superblock & BGD Parser** | **Certified** | Guards against division-by-zero, invalid log block sizes, corrupt descriptors, and bad magic. |
| **EXT2 Inode & Block Allocation** | **Certified** | Fully tested across 10 cold boots; on-disk inode zeroing prevents orphan inodes in `e2fsck`. |
| **Sparse Backup Superblock Sync** | **Certified** | Primary and backup superblocks/BGDs (groups 1, 3, 5, 7, 9, 25, 27) synchronized on `ext2_sync()`. |
| **VFS Prefix Matching & Routing**| **Certified** | Directory boundary matching enforced (`norm[mplen] == '/' \|\| norm[mplen] == '\0'`). |
| **VFS Root Pivot & Rollback** | **Certified** | `vfs_switch_root` snapshots mount table and restores `/` as `initrd` on any mount failure. |
| **Sysconfig Parser** | **Certified** | Safe defaults for missing files; bounded string copying prevents buffer overflows. |
| **Emergency Initrd Recovery** | **Certified** | 100% verified across Tests A through E; systems remain in initrd without bootloops. |
| **Host `e2fsck` Consistency** | **Certified** | Clean exit status 0 (0 errors, 46 files, 119,282 blocks). |
| **ATA Bus-Master DMA** | **Not Implemented** | Currently operates in Programmed I/O (PIO) mode; scheduled for Sprint 4. |
| **EXT3/EXT4 Journal Replay** | **Not Implemented** | EXT2 without journaling; relies on synchronous block writes and `ext2_sync()`. |
| **Native UEFI Boot & GPT** | **Not Implemented** | Legacy BIOS / CSM and MBR only; scheduled for Sprint 4 UEFI enablement. |
| **Physical Bare-Metal Hardware** | **Untested** | Validated in QEMU virtualized environment; hardware matrix scheduled for Sprint 3 Phase 3. |

---

## 3. Recommended Roadmap & Next Phase Objectives

1. **Sprint 3, Phase 3: Hardware Compatibility Matrix & Boot Media Verification:**
   - Prepare bootable physical USB media with hybrid MBR/El Torito ISO images.
   - Test on legacy BIOS bare-metal test machines (Pentium 4, Core 2 Duo, AMD Athlon).
   - Validate IDE/SATA legacy compatibility modes in hardware BIOS.
2. **Sprint 4: Storage Performance & Bus-Master DMA:**
   - Introduce ATA bus-master DMA engine via PCI IDE controller (`0x0101`).
   - Implement AHCI SATA command list and FIS engine.
   - Benchmark disk I/O throughput from userspace applications.

