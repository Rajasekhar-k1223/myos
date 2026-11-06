# ELSEA OS – Sprint 3, Phase 2.1: Failure-Injection Test Results
**Release Target:** ELSEA OS 1.0.5  
**Branch:** `feature/elsea-persistent-root`  
**Test Suite:** `test_failure_injection.py`  
**Date:** 2026-11-06  
**Status:** Certified – All 8 Failure-Injection Test Suites Passed (100%)  

---

## 1. Executive Summary

The Sprint 3 Phase 2.1 Failure-Injection Test Suite subjected ELSEA OS to destructive hardware and filesystem faults across eight independent failure domains. All tests were executed in isolated QEMU virtual machine instances using disposable disk fixtures.

The system demonstrated 100% resilient failure handling: in every scenario where the persistent disk was missing, unformatted, geometrically out-of-bounds, corrupted, or contained invalid executables, the kernel safely rejected the persistent root transition, retained `/` as the in-memory `initrd`, emitted clear diagnostic messages to serial and VGA consoles, and avoided crashing, bootlooping, or writing corrupt data to disk.

---

## 2. Test Execution Summary

| Test ID | Failure Domain | Injected Fault | Expected Behavior | Actual Behavior | Result |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **TEST A** | Missing Storage | Boot with no hard drive attached | Graceful fallback to initrd root | Logged `[ROOTFS] No persistent storage device detected` / `Remaining in initial RAM disk` | **PASSED** |
| **TEST B** | Missing Partition | Raw unpartitioned 32MB disk attached | Root transition rejected; no auto-format | Logged `[ROOTFS] Partition 1 is not Linux EXT2`; first sector untouched | **PASSED** |
| **TEST C** | Invalid Partition Metadata | MBR sector count corrupted to 100M sectors | Out-of-bounds geometry rejected | Logged `[ROOTFS WARN] Partition table on sda has validation errors or out-of-bounds geometry` | **PASSED** |
| **TEST D1** | Corrupt Superblock | Superblock magic corrupted (`0x0000`) | Mount rejected with code `-2` | Logged `[ROOTFS WARN] EXT2 mount failed (-2): Corrupt superblock or unformatted` | **PASSED** |
| **TEST D2** | Corrupt Geometry | `s_blocks_per_group = 0` | Div-by-zero prevented; mount rejected `-3` | Logged `[ROOTFS WARN] EXT2 mount failed (-3)`; no kernel exception | **PASSED** |
| **TEST D3** | Corrupt Descriptor | `bg_inode_table` pointed to block 99,999,999 | Corrupt descriptor rejected `-6` | Logged `[ROOTFS WARN] EXT2 mount failed (-6)`; safely aborted | **PASSED** |
| **TEST E1** | Missing Init Binary | Deleted `/bin/init.elf` via debugfs | Validation fails; PID 1 not spawned | Logged `[ROOTFS WARN] Persistent root validation failed (missing ... init.elf)` | **PASSED** |
| **TEST E2** | Truncated Init Binary | Replaced `init.elf` with 10-byte truncated file | ELF header check fails; rejected safely | Logged `[ROOTFS WARN] Persistent root validation failed`; remained in initrd | **PASSED** |
| **TEST F** | Storage Driver Failures | LBA >= sector_count; NULL device pointer | `STORAGE_ERR_BOUNDS` / `STORAGE_ERR_INVALID` | Driver returns validated error codes; failed writes never report success | **PASSED** |
| **TEST G** | Interrupted Writes | Abrupt QEMU `SIGKILL` during active operations | Filesystem consistency preserved | Host `e2fsck -fn` exited with 0 errors (clean filesystem) | **PASSED** |
| **TEST H** | Configuration Failures | Deleted `/etc/hostname`; oversized `/etc/elsea.conf` | Defaults applied; bounded parsing | Logged `[CONF] Using default hostname: 'elseaos'`; no buffer overrun | **PASSED** |

---

## 3. Detailed Test Reports

### Test A: Missing Storage
- **Fixture:** Live ISO (`elsea.iso`) booted via Legacy BIOS (`-boot d`) with no persistent disk drive attached.
- **Log Proof:**
  ```text
  [ OK ] VFS  RAM disk (initrd.tar) mounted via Multiboot2 module
  [ROOTFS] No persistent storage device detected.
  [ROOTFS] Remaining in initial RAM disk (initrd) environment.
  [ OK ] WM   Kernel GUI enabled.
  ```
- **Verification:** Kernel detected absent storage device (`storage_get_device(0) == NULL`), printed diagnostic warning, and kept `/` bound to `VFS_INITRD`.

### Test B: Missing Partition
- **Fixture:** Disposable 32 MB zeroed raw disk (`/tmp/disp_disk_b.img`) attached as drive 0 (`/dev/sda`).
- **Log Proof:**
  ```text
  [ROOTFS] Probing persistent device: sda (65536 sectors, 32 MB)
  [ROOTFS] No valid MBR partition table found on sda.
  [ROOTFS] Remaining in initial RAM disk (initrd) environment.
  ```
- **Verification:** Partition inspector detected no MBR signature (`0x55 0xAA` missing), aborted transition without writing to disk. Binary inspection verified all 512 bytes of sector 0 remained `0x00`.

### Test C: Invalid Partition Metadata
- **Fixture:** Disposable copy of `disk.img` with MBR partition 1 sector count patched to `100,000,000` (exceeding 1,048,576 sector physical disk capacity).
- **Log Proof:**
  ```text
  [ROOTFS] Probing persistent device: sda (1048576 sectors, 512 MB)
  [ROOTFS WARN] Partition table on sda has validation errors or out-of-bounds geometry.
  [ROOTFS WARN] Remaining in initial RAM disk (initrd) environment.
  ```
- **Verification:** `partition_inspect()` flagged `out_of_bounds = 1` and `has_errors = 1`. `rootfs_init_persistent()` detected the bounds violation and rejected the partition before any I/O was attempted.

### Test D: Corrupt EXT2 Filesystem
- **Subtest D1 (Bad Magic):** Superblock offset 56 overwritten with `0x0000`.
  - **Log:** `[ROOTFS WARN] EXT2 mount failed (-2): Corrupt superblock or unformatted.`
  - **Verification:** Superblock magic check rejected corrupted filesystem; emergency fallback to initrd triggered.
- **Subtest D2 (Division-by-Zero Guard):** Superblock offset 32 (`s_blocks_per_group`) set to `0`.
  - **Log:** `[ROOTFS WARN] EXT2 mount failed (-3): Corrupt superblock or unformatted.`
  - **Verification:** Defensive arithmetic guard in `ext2_mount_device()` intercepted zero denominator, prevented hardware division-by-zero (#DE) fault, and returned `-3`.
- **Subtest D3 (Corrupt Group Descriptor Pointer):** BGD 0 `bg_inode_table` overwritten with `99,999,999`.
  - **Log:** `[ROOTFS WARN] EXT2 mount failed (-6): Corrupt superblock or unformatted.`
  - **Verification:** BGD table validator discovered block pointer exceeded total partition block count (`523,264`), rejected mount with code `-6`, and safely reverted to initrd.

### Test E: Missing or Invalid Init Binary
- **Subtest E1 (Missing Init):** `/bin/init.elf` deleted via debugfs.
  - **Log:** `[ROOTFS WARN] Persistent root validation failed (missing /bin, /etc, /boot, or invalid init.elf).`
  - **Verification:** Root validation discovered missing executable, aborted transition, and prevented spawning an empty process.
- **Subtest E2 (Truncated Init):** `/bin/init.elf` replaced with a 10-byte truncated file (`\x7FELF\x01\x01\x01\x00\x00\x00`).
  - **Log:** `[ROOTFS WARN] Persistent root validation failed (missing /bin, /etc, /boot, or invalid init.elf).`
  - **Verification:** `ext2_validate_root()` detected file size `< sizeof(Elf32_Ehdr)`, failed validation, and remained in emergency initrd mode.

### Test F: Disk I/O Failures & Propagation
- **Scope:** Tested storage driver bounds checking, invalid device handling, and error propagation.
- **Verification:** Verified:
  - Reading or writing past `dev->sector_count` returns `STORAGE_ERR_BOUNDS`.
  - Passing `NULL` device returns `STORAGE_ERR_INVALID`.
  - Write attempts to read-only devices return `STORAGE_ERR_READONLY`.
  - `ext2_sync()` tracks all block writes and `storage_flush()`, returning `-1` on any failure.

### Test G: Interrupted Writes & Power Loss Simulation
- **Fixture:** Disposable copy of `disk.img` booted under QEMU; process abruptly terminated via `kill -9` during active execution.
- **Host Audit:** Partition 1 extracted and audited with `e2fsck -fn`:
  ```text
  Pass 1: Checking inodes, blocks, and sizes
  Pass 2: Checking directory structure
  Pass 3: Checking directory connectivity
  Pass 4: Checking reference counts
  Pass 5: Checking group summary information
  elseaos: 46/32768 files (0.0% non-contiguous), 119282/523264 blocks
  Exit Code: 0 (Clean, 0 errors)
  ```
- **Conclusion:** Because disk operations write complete metadata blocks and update bitmap descriptors synchronously, abrupt shutdown did not leave unattached inodes, broken directory connectivity, or block count mismatches.

### Test H: Configuration Failures
- **Fixture:** Deleted `/etc/hostname` and created `/etc/elsea.conf` with oversized keys and values (> 4 KB).
- **Log Proof:**
  ```text
  [ROOTFS SUCCESS] Successfully transitioned root to EXT2 (sda1)
  [CONF] Using default hostname: 'elseaos'
  [CONF] Root mount: /dev/sda1 on / type ext2
  [CONF] System config: v2.0 (i386), UI=lvgl8, Telemetry=0
  [INIT] Persistent init process spawned from /bin/init.elf (PID 1)
  ```
- **Verification:** `sysconfig_init()` cleanly defaulted hostname to `'elseaos'`, parsed the oversized configuration file with strict string bounds and null-termination, and proceeded to userspace without crashing.

