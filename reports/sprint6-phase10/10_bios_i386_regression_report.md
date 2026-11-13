# ELSEA OS – Sprint 6 Phase 10: Legacy BIOS i386 Dual-Boot Regression Report

## 1. Regression Mandate and Preservation Rules

ELSEA OS maintains a strict dual-boot architecture:
1. **64-bit UEFI Long Mode**: The modern target for Sprint 6 networking, multi-window LVGL compositor, and ELF-64 user applications.
2. **32-bit Legacy BIOS (i386 Protected Mode)**: The baseline established and frozen in Sprint 3 (commit `1c8ab536ed5d2594f72a5aa420860a277df5d009`), featuring MBR partitioning, Ext2 persistent root filesystem, and persistent boot counter.

A primary requirement of Sprint 6 Phase 10 is the absolute preservation of the separate i386 codebase and the verification that no 64-bit networking additions introduced breaking regressions.

## 2. Test Execution & Cold Reboot Cycle Verification

The automated verification harness `test_persistent_root.py` was executed directly against `disk.img`:

- **Test Suite**: Sprint 3 Phase 2 Persistent Root Test Suite.
- **Execution Mode**: Direct disk boot (`qemu-system-i386 -m 2048M -drive file=disk.img,format=raw -boot c`).
- **Initial On-Disk Boot Count**: 65 boots.
- **Executed Cycles**:
  - **Boot 1 (Boot #66)**: Direct MBR boot, ATA driver detection, Ext2 root filesystem transition, creation of `/home/user_test.txt`, modification of `/etc/test.conf`, deletion of `/tmp/temp_token.txt`. Desktop compositor active and screenshot captured. `PASS`.
  - **Boot 2 (Boot #67 - Cold Reboot 1)**: System shutdown and cold restart. Verification of boot counter increment to #67. Desktop compositor reached. `PASS`.
  - **Boot 3 (Boot #68 - Cold Reboot 2)**: System shutdown and cold restart. Verification of boot counter increment to #68. Desktop compositor reached. `PASS`.
  - **Host Filesystem Integrity Audit**: Extracted partition 1 (`dd skip=2048 count=1046528`). Executed `e2fsck -fn`:
    `Pass 1: Checking inodes, blocks, and sizes`
    `Pass 2: Checking directory structure`
    `Pass 3: Checking directory connectivity`
    `Pass 4: Checking reference counts`
    `Pass 5: Checking group summary information`
    `elseaos: 46/32768 files (0.0% non-contiguous), 119282/523264 blocks`
    Return code: 0 (`CLEAN`).
  - **On-Disk File Verification**: Checked contents of persistent files using `debugfs`:
    - `/var/boot_count.txt`: Verified contains `68`.
    - `/home/user_test.txt`: Verified contains `ELSEA OS persistent user home profile initialized.`.
    - `/etc/test.conf`: Verified contains `persist_mode=verified_active`.
    - `/tmp/temp_token.txt`: Verified deleted (`File not found`).

## 3. Summary Verdict

- **Test Results**: **18 / 18 Tests Passed (100.0%)**.
- **Regressions**: **0 detected**.
- **Preservation Status**: Frozen RC-1 commit `1c8ab53` remains completely intact and functional in parallel with the 64-bit UEFI build.
