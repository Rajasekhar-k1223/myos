# ELSEA OS – Sprint 4 Phase 3 Report
# 64-Bit Persistent Root Transition Engine

## 1. Overview

The persistent root transition engine (`src/arch/x86_64/kernel/rootfs64.c` and `rootfs64.h`) is responsible for pivoting the system root from the initial ramdisk (`initrd.tar`) to the persistent EXT2 partition on storage (`/dev/sda`), while maintaining the ramdisk at `/initrd` for emergency fallback.

## 2. Transition Sequence

```
[INITRD Boot]
/ -> TAR initrd (in-memory)

[Step 1: Storage Discovery]
Probe block device 0 (/dev/sda via Primary ATA PIO)

[Step 2: Partition Inspection]
Inspect GPT / MBR -> locate partition with Linux filesystem GUID (LBA 133120..513119)

[Step 3: Staging Mount]
Mount EXT2 at /mnt/ext2 in VFS

[Step 4: Hierarchy & Integrity Validation]
Audit presence of /bin, /etc, /boot, /var; confirm /bin/init.elf and configs exist

[Step 5: Atomic Root Pivot]
vfs64_switch_root("/mnt/ext2"):
  - Old root (TAR) -> /initrd (Recovery ramdisk)
  - New root (EXT2) -> / (Persistent read-write)

[Step 6: Configuration Ingestion]
Parse /etc/hostname, /etc/fstab, /etc/elsea.conf
```

## 3. Idempotency & Rollback Guarantees

- `s_persistent_active` flag prevents duplicate pivot attempts. Subsequent calls acknowledge the active state and return cleanly (`return 1`).
- If storage device discovery, partition table reading, or EXT2 hierarchy validation fails at any stage, the staging mount at `/mnt/ext2` is unmounted and the system remains safely on the initial ramdisk (`/ -> TAR initrd`).

## 4. Test Results (Test D)

- `D.1 Persistent root successfully transitioned`: PASS
- `D.2 Initrd recovery filesystem accessible at /initrd`: PASS
- `D.3 Repeated root transition is idempotent`: PASS

