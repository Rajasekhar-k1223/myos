# ELSEA OS – Sprint 3, Phase 2.1: Root Filesystem Reliability Audit Report
**Target System:** ELSEA OS (32-bit x86 Protected Mode, Legacy BIOS / CSM, MBR Partitioning, EXT2 Rootfs)  
**Branch:** `feature/elsea-persistent-root`  
**Base Release:** `release/elsea-os-rc1` (Commit `1c8ab53`)  
**Date:** 2026-11-06  
**Status:** Audit Completed – Deficiencies Identified & Remediation Plan Defined  

---

## 1. Executive Summary

This reliability audit evaluates the persistent root filesystem architecture implemented in Sprint 3 Phase 2. The audit traced the boot sequence, verified branch isolation, scrutinized VFS mounting semantics, analyzed EXT2 block and inode management, evaluated system configuration parsers, and tested boundary resilience.

Twelve distinct reliability and safety risks were discovered across VFS namespace management, EXT2 metadata validation, partition bounds verification, ELF loader security, and error propagation. This report documents these findings and outlines the remediation actions required before executing the failure-injection test matrix.

---

## 2. Repository & Branch Integrity Verification

1. **Active Branch:** `feature/elsea-persistent-root`
2. **Release Branch Audit:**
   - Commit: `1c8ab536ed5d2594f72a5aa420860a277df5d009` (`release/elsea-os-rc1`)
   - Working tree: Clean, unmodified, verified untouched.
3. **Target Disk Scope:**
   - All destructive tests and failure-injection simulations are strictly confined to disposable QEMU virtual disk images (`/tmp/disposable_disk_*.img`).
   - The host system disk and development repositories are isolated and protected.

---

## 3. Architecture Trace: Boot to Persistent Root

```
BIOS / CSM Boot
  │
  ▼
MBR Sector 0 (Stage 1 Bootloader)
  │
  ▼
GRUB 2.06 Core Image (LBA 1..64)
  │
  ▼
Multiboot2 Kernel Entry (src/kernel.c: kernel_main)
  │
  ├── Parse Multiboot2 tags (cmdline, framebuffer, mmap, initrd)
  ├── Initialize Core (GDT, IDT, PIT, Keyboard, Mouse)
  ├── Initialize Memory (PMM, Paging, Kernel Heap)
  ├── Initialize Storage (ATA IDE, AHCI SATA, NVMe)
  ├── Initialize VFS (Mount initrd.tar as initial root "/")
  │
  ▼
Command-Line Branch Evaluation:
  ├── If "installer" in cmdline -> Live ISO mode:
  │     Remain in initrd root ("/") -> Launch LVGL installer wizard
  │
  └── If no "installer" in cmdline -> Direct Disk Boot:
        Invoke rootfs_init_persistent() (src/rootfs.c)
          ├── Step 1: Discover device 0 (/dev/sda)
          ├── Step 2: Inspect MBR partition table (start LBA 2048, type 0x83)
          ├── Step 3: Mount EXT2 partition via ext2_mount_device(dev, 2048)
          ├── Step 4: Validate root hierarchy & ELF32 init header (ext2_validate_root)
          ├── Step 5: Pivot root via vfs_switch_root("/")
          │     ├── Relocate initrd to /initrd
          │     ├── Unmount /mnt/ext2 alias
          │     └── Mount EXT2 at /
          ├── Step 6: Parse configs (/etc/hostname, /etc/fstab, /etc/elsea.conf)
          ├── Step 7: Spawn Ring 3 init daemon (/bin/init.elf, PID 1)
          └── Step 8: Initialize LVGL desktop compositor
```

---

## 4. Identified Failure Risks & Vulnerabilities

### Finding 1: VFS Longest-Prefix Matching Boundary Error
- **Location:** [`src/vfs.c`](file:///home/ubuntu/myos/src/vfs.c#L60-L74)
- **Defect:** `vfs_find_mount()` compares `strncmp(norm, mounts[i].mount_point, mplen) == 0` without verifying that the next character in `norm` is `/` or `\0`.
- **Consequence:** Paths like `/initrd_test` or `/initrd_log` match mount point `/initrd`, stripping `/initrd` and misrouting the relative path `_test` to the initrd filesystem.
- **Remediation:** Enforce boundary check `(mplen == 1 || norm[mplen] == '/' || norm[mplen] == '\0')`.

### Finding 2: Lack of Atomic Rollback in `vfs_switch_root()`
- **Location:** [`src/vfs.c`](file:///home/ubuntu/myos/src/vfs.c#L142-L168)
- **Defect:** `vfs_switch_root()` renames `/` to `/initrd` before calling `vfs_mount("/", VFS_EXT2, 0)`. If `vfs_mount()` fails, the root `/` is unmounted with no rollback, leaving VFS without a root.
- **Consequence:** Permanent VFS crash if mounting fails during transition.
- **Remediation:** Snapshot mount table state and restore `/` as `VFS_INITRD` if `vfs_mount("/", VFS_EXT2, 0)` fails.

### Finding 3: Lack of Concurrency & Idempotency Protection in `vfs_switch_root()`
- **Location:** [`src/vfs.c`](file:///home/ubuntu/myos/src/vfs.c#L142-L168)
- **Defect:** If `s_is_persistent == 1`, calling `vfs_switch_root()` again renames the active EXT2 root `/` to `/initrd`, corrupting the initrd mount.
- **Remediation:** If `s_is_persistent` is already 1, immediately return 0 (no-op).

### Finding 4: Explicit `/initrd` Path Routing Ambiguity
- **Location:** [`src/vfs.c`](file:///home/ubuntu/myos/src/vfs.c#L406-L448)
- **Defect:** In `vfs_read_all()`, when `s_is_persistent || ext2_is_mounted()`, all paths are queried against EXT2 first, even if the path explicitly requests `/initrd/...`.
- **Remediation:** Explicitly check for `/initrd` prefix in `vfs_read_all()` and route directly to `tar_get_file()`.

### Finding 5: Partition Bounds & Error Flags Ignored by Root Transition
- **Location:** [`src/rootfs.c`](file:///home/ubuntu/myos/src/rootfs.c#L110-L128)
- **Defect:** `rootfs_init_persistent()` inspects MBR but only checks `scheme == TABLE_SCHEME_MBR` and `type_code == 0x83`. It ignores `part_info.has_errors`, `partitions[0].out_of_bounds`, and `!partitions[0].is_valid`.
- **Consequence:** Corrupt MBR with overflowing partition bounds or overlapping ranges is accepted, leading to out-of-bounds storage I/O.
- **Remediation:** Validate `part_info.has_errors == 0`, `partitions[0].is_valid == 1`, and `partitions[0].out_of_bounds == 0`.

### Finding 6: Superblock Division-by-Zero in EXT2 Mount
- **Location:** [`src/ext2.c`](file:///home/ubuntu/myos/src/ext2.c#L282-L289)
- **Defect:** `bgd_count` is calculated via:
  `bgd_count = (sb->s_blocks_count + sb->s_blocks_per_group - 1) / sb->s_blocks_per_group;`
  If `sb->s_blocks_per_group == 0` or `sb->s_inodes_per_group == 0`, a hardware division-by-zero exception (#DE) crashes the kernel.
- **Remediation:** Check `sb->s_blocks_per_group == 0 || sb->s_inodes_per_group == 0`, `sb->s_log_block_size > 2`, `sb->s_blocks_count == 0`, `sb->s_inodes_count == 0`, and reject before arithmetic.

### Finding 7: Group Descriptor Table Corruption Vulnerability
- **Location:** [`src/ext2.c`](file:///home/ubuntu/myos/src/ext2.c#L290-L313)
- **Defect:** Group descriptor block pointers (`bg_block_bitmap`, `bg_inode_bitmap`, `bg_inode_table`) are not validated against total block count.
- **Consequence:** Corrupt group descriptors pointing outside disk capacity cause out-of-bounds reads/writes.
- **Remediation:** Validate that all group descriptor metadata blocks are `< sb->s_blocks_count`.

### Finding 8: Directory Entry Bounds & Loop Vulnerability
- **Location:** [`src/ext2.c`](file:///home/ubuntu/myos/src/ext2.c#L373-L415)
- **Defect:** In `ext2_lookup_entry_in_dir()`, corrupted directory entries with `rec_len < 8` or `off + rec_len > block_size` cause infinite loops or out-of-bounds buffer reads.
- **Remediation:** Guard `if (de->rec_len < 8 || off + de->rec_len > block_size) break;`.

### Finding 9: ELF Program Header & Bounds Validation
- **Location:** [`src/elf.c`](file:///home/ubuntu/myos/src/elf.c#L212-L270) & [`src/ext2.c`](file:///home/ubuntu/myos/src/ext2.c#L975-L985)
- **Defect:** `ext2_validate_root()` only checks the first 52 bytes of `init.elf`. It does not verify program header offsets, sizes, or segment table bounds.
- **Remediation:** Validate that `header->e_phoff + (header->e_phnum * sizeof(Elf32_Phdr)) <= file_size`, `header->e_phnum > 0`, and each `PT_LOAD` segment satisfies `p_offset + p_filesz <= file_size`.

### Finding 10: `ext2_sync()` Error Propagation
- **Location:** [`src/ext2.c`](file:///home/ubuntu/myos/src/ext2.c#L213-L251)
- **Defect:** `ext2_sync()` always returned 0, ignoring disk write failures or flush errors.
- **Remediation:** Check write results and `storage_flush()`, returning `-1` if any write fails.

### Finding 11: Sysconfig Line Truncation & Parsing Bounds
- **Location:** [`src/sysconfig.c`](file:///home/ubuntu/myos/src/sysconfig.c#L50-L138)
- **Defect:** Oversized lines in `/etc/fstab` or `/etc/elsea.conf` could lead to improper tokenization or un-terminated strings.
- **Remediation:** Ensure all string targets are bounded, null-terminated, and safe defaults are retained on any parse anomaly.

### Finding 12: Recovery Fallback Path Definition
- **Location:** [`src/rootfs.c`](file:///home/ubuntu/myos/src/rootfs.c#L100-L168)
- **Requirement:** If storage is absent, partition is invalid, EXT2 is corrupted, or init binary fails validation, the kernel must:
  1. Print clear diagnostic logs to serial and terminal.
  2. Remain with `/` mounted to `initrd`.
  3. NOT attempt to format or write to the disk.
  4. NOT enter an endless boot loop.
  5. Fallback safely to the interactive installer / recovery shell.

---

## 5. Audit Conclusion & Next Steps

The remediation plan addresses all 12 findings through targeted defensive checks in `src/vfs.c`, `src/rootfs.c`, `src/ext2.c`, `src/elf.c`, and `src/sysconfig.c`. Following code updates and kernel recompilation, automated failure-injection tests A through H will be executed against dedicated disposable disk fixtures.

