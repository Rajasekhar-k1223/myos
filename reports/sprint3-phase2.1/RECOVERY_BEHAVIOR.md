# ELSEA OS – Sprint 3, Phase 2.1: Recovery Behavior Specification
**Document:** System Failure-Recovery Architecture & Behavior Specification  
**Branch:** `feature/elsea-persistent-root`  
**Date:** 2026-11-06  
**Status:** Certified Architecture Specification  

---

## 1. Architectural Philosophy

The ELSEA OS persistent root transition engine follows a strict "Do No Harm" failure-containment policy:
1. **Never Brick the Host or Target:** Under no circumstance will the kernel attempt an automatic format, overwrite the MBR, or wipe unknown partitions upon encountering an unrecognized or corrupted disk.
2. **Deterministic Fallback:** If the persistent root cannot be validated with 100% confidence, the system never halts blindly and never enters a reboot loop. It falls back to the in-memory RAM disk (`initrd.tar`) mounted at `/`.
3. **Preserve Operational Control:** In fallback mode, the kernel maintains all core drivers (VESA display, keyboard, mouse, multitasking, filesystem inspection tools) and surfaces clear diagnostic messages, allowing the user or recovery scripts to inspect, repair, or reinstall the operating system.

---

## 2. Failure Detection & Fallback Pipeline

The recovery state machine evaluates seven distinct validation gates during boot:

```
                      [Kernel Boot Entry]
                               │
               Has "installer" boot command-line tag?
                             /   \
                         YES/     \NO
                           /       \
             [Live ISO Mode]       [Direct Disk Boot Mode]
                   │                         │
            Remain in initrd        Gate 1: Device Discovery
                   │               (storage_get_device(0))
                   │                         │ Fails
                   │                         ▼
                   │               [LOG: No storage detected]
                   │               [RECOVER: Fallback to initrd]
                   │                         │
                   │                Gate 1 Passes
                   │                         ▼
                   │               Gate 2: MBR Partition Check
                   │               (partition_inspect)
                   │                         │ Fails (bounds/type/errors)
                   │                         ▼
                   │               [LOG: Partition errors detected]
                   │               [RECOVER: Fallback to initrd]
                   │                         │
                   │                Gate 2 Passes
                   │                         ▼
                   │               Gate 3: EXT2 Superblock & BGD
                   │               (ext2_mount_device)
                   │                         │ Fails (magic/div0/ptrs)
                   │                         ▼
                   │               [LOG: EXT2 mount failed (-2,-3,-6)]
                   │               [RECOVER: Emergency mode on initrd]
                   │                         │
                   │                Gate 3 Passes
                   │                         ▼
                   │               Gate 4: Root Hierarchy & Init Validation
                   │               (ext2_validate_root)
                   │                         │ Fails (missing dir/bad ELF)
                   │                         ▼
                   │               [LOG: Persistent root validation failed]
                   │               [RECOVER: Emergency mode on initrd]
                   │                         │
                   │                Gate 4 Passes
                   │                         ▼
                   │               Gate 5: Atomic Root Pivot
                   │               (vfs_switch_root)
                   │                         │ Fails
                   │                         ▼
                   │               [VFS Rollback: Restore initrd to /]
                   │               [RECOVER: Fallback to initrd]
                   │                         │
                   │                Gate 5 Passes
                   │                         ▼
                   │               [Persistent Root Active]
                   │               ├── Load configs (/etc/hostname, /etc/fstab)
                   │               ├── Spawn PID 1 (/bin/init.elf)
                   │               └── Launch Desktop Compositor
                   │
                   ▼
         [Interactive Desktop / Installer Environment]
```

---

## 3. Failure Manifest & Response Matrix

| Failure Condition | Detection Mechanism | Kernel Console Message | Recovery State | Automatic Action | User Action Required |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **No Hard Disk Detected** | `storage_get_device(0) == NULL` | `[ROOTFS] No persistent storage device detected. Remaining in initial RAM disk (initrd) environment.` | Initrd Root (`/`) | Boot proceeds in Live / RAM mode; desktop launches. | Attach physical disk or configure VM drive. |
| **Blank / Corrupted MBR** | `partition_inspect() != STORAGE_OK` or `scheme != TABLE_SCHEME_MBR` | `[ROOTFS] No valid MBR partition table found on sda. Remaining in initial RAM disk (initrd) environment.` | Initrd Root (`/`) | Disk is left unmodified; installer wizard is made available. | Run installer to partition disk. |
| **Non-Linux Partition** | `partitions[0].type_code != 0x83` | `[ROOTFS] Partition 1 is not Linux EXT2 (0x83). Remaining in initial RAM disk (initrd) environment.` | Initrd Root (`/`) | Existing partitions are preserved untouched. | Select correct install partition. |
| **Geometry Overflow / MBR Tampering** | `has_errors == 1` or `out_of_bounds == 1` | `[ROOTFS WARN] Partition table on sda has validation errors or out-of-bounds geometry.` | Initrd Root (`/`) | Storage I/O to out-of-bounds LBA is rejected. | Re-partition with valid boundary limits. |
| **Corrupt EXT2 Superblock** | `sb->s_magic != 0xEF53` | `[ROOTFS WARN] EXT2 mount failed (-2): Corrupt superblock or unformatted. Entering recoverable emergency mode on initrd.` | Emergency Initrd (`/`) | Disk is unmounted; no writes attempted. | Run filesystem repair or reinstall. |
| **Corrupt Geometry / Arithmetic Fault** | `s_blocks_per_group == 0` or `log_block_size > 2` | `[ROOTFS WARN] EXT2 mount failed (-3): Corrupt superblock or unformatted.` | Emergency Initrd (`/`) | Division-by-zero is trapped before arithmetic; mount aborted. | Run filesystem repair or reformat. |
| **Corrupt Inode / Block Pointer in BGD** | `bg_inode_table >= s_blocks_count` | `[ROOTFS WARN] EXT2 mount failed (-6): Corrupt superblock or unformatted.` | Emergency Initrd (`/`) | Out-of-bounds metadata traversal prevented. | Run `e2fsck` from live recovery tools. |
| **Missing `/bin/init.elf`** | `ext2_lookup("bin/init.elf") != 0` | `[ROOTFS WARN] Persistent root validation failed (missing /bin, /etc, /boot, or invalid init.elf).` | Emergency Initrd (`/`) | Prevents spawning broken process; recovery tools launched. | Reinstall OS payload to target disk. |
| **Corrupted / Truncated ELF32 Header** | `file_size < 52` or `e_ident_mag != ELF_MAGIC` | `[ROOTFS WARN] Persistent root validation failed (missing /bin, /etc, /boot, or invalid init.elf).` | Emergency Initrd (`/`) | Prevents invalid Ring 3 transition; recovery shell active. | Restore valid binary. |
| **Missing `/etc/hostname`** | `vfs_read_all("/etc/hostname") != 0` | `[CONF] Using default hostname: 'elseaos'` | Persistent Root (`/`) | Automatic fallback to default hostname; non-fatal. | None (system operates normally). |
| **Missing `/etc/fstab`** | `vfs_read_all("/etc/fstab") != 0` | None (retains root device defaults) | Persistent Root (`/`) | Automatic fallback to `/dev/sda1 on / ext2`; non-fatal. | None. |
| **Oversized `/etc/elsea.conf`** | Config file exceeds 4 KB with 500-char keys | `[CONF] System config: v2.0 (i386), UI=lvgl8, Telemetry=0` | Persistent Root (`/`) | Bounded line truncation; safe defaults preserved; non-fatal. | None. |

---

## 4. Recovery Environment vs Live Installer

When an unrecoverable persistent-root fault occurs:
1. **Fallback VFS Mounts:**
   - `/` remains `VFS_INITRD` (read-only, populated with full operating system tools, libraries, shell, and utilities).
   - `/mnt/fat` is mounted if a FAT partition is detected.
   - Any corrupt EXT2 partition remains unmounted to prevent write amplifications.
2. **Interactive UI Selection:**
   - The kernel's desktop display server initializes in 1024x768 GOP/VESA framebuffer mode.
   - Because `rootfs_is_persistent()` returns `0`, the system automatically surfaces the interactive graphical environment with access to:
     - The ELSEA OS Installer wizard (enabling clean reinstallation onto the target disk).
     - The terminal application for diagnostics and inspection.
     - Storage inspection utilities (`diskutil`).
3. **No Unintended Destructive Actions:**
   - The installer requires two-level confirmation (Step 17 modal dialog and explicit authorization checkbox) before modifying any disk.
   - No automatic repair or formatting is ever performed.

