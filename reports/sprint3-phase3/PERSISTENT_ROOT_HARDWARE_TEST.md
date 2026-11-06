# ELSEA OS – Persistent Root Subsystem & Hardware Test Evaluation
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **BLOCKED – PHYSICAL HARDWARE NOT AVAILABLE**

---

## 1. Executive Summary

This report evaluates the architecture and deployment readiness of the ELSEA OS persistent root filesystem for physical hardware environments.

In Sprint 3 Phase 2 and Phase 2.1, the persistent root filesystem architecture was developed, tested, and certified in disposable virtual environments. The architecture transitions execution from the initial RAM disk (`/initrd`) to a native EXT2 filesystem on persistent storage, launching userspace `/bin/init.elf` as PID 1.

Under the Mandatory Safety Rules of Sprint 3 Phase 3, this subsystem was evaluated for bare-metal deployment. Because the physical test host lacks Legacy BIOS / CSM support, lacks legacy IDE ports, and contains no secondary disposable physical drive, physical deployment was marked **BLOCKED – PHYSICAL HARDWARE NOT AVAILABLE**. No destructive operations were performed on any physical or host drive.

---

## 2. Persistent Root Architecture Overview

The ELSEA OS persistent root architecture employs a dual-stage filesystem transition:

```
+-----------------------------------------------------------------------------------+
|                        PERSISTENT ROOT BOOT LIFECYCLE                             |
+-----------------------------------------------------------------------------------+
|  1. GRUB BIOS Bootloader:                                                         |
|     Loads elsea.bin (kernel) and initrd.tar (RAM archive) into RAM.               |
|                                                                                   |
|  2. Stage 1: Initrd Mount:                                                        |
|     Kernel mounts TAR filesystem as temporary root (/). Storage drivers init.     |
|                                                                                   |
|  3. Stage 2: Persistent Root Discovery:                                           |
|     Kernel parses MBR partition table on target drive (start LBA 2048, type 0x83).|
|     Kernel reads EXT2 Superblock (LBA 2050) and validates magic 0xEF53.           |
|                                                                                   |
|  4. Stage 3: Root Transition (VFS Re-root):                                       |
|     Kernel mounts EXT2 partition as persistent root (/), re-parenting initrd to   |
|     /initrd for fallback and recovery tools.                                      |
|                                                                                   |
|  5. Stage 4: Userspace Handoff:                                                   |
|     Kernel executes /bin/init.elf as PID 1 from EXT2 root. Init spawns compositor |
|     and LVGL v8 desktop environment.                                              |
|                                                                                   |
|  6. Stage 5: State Persistence:                                                   |
|     User files, system configuration, and logs (/var/log/boot.log) are written    |
|     directly to EXT2 blocks, surviving subsequent cold boots.                     |
+-----------------------------------------------------------------------------------+
```

---

## 3. Virtual Environment Verification Baseline

Prior to hardware validation, the persistent root architecture achieved full certification in the virtual test environment (`feature/elsea-persistent-root` and `reports/sprint3-phase2.1/`):

1. **Cold Boot Persistence:** Verified across 3 consecutive cold boots using disposable 512 MB QEMU disk images (`disk.img`).
2. **Filesystem Consistency:** Verified host-side with `e2fsck -fn disk.img -b 1024 -O ^dir_index` returning exit code `0` (clean, zero errors).
3. **Recovery Robustness:** Verified under 4 synthetic failure injection scenarios:
   - Missing target storage: Fallback to initrd recovery shell.
   - Corrupt partition table: Fallback to initrd recovery shell.
   - Corrupted EXT2 superblock: Fallback to initrd recovery shell.
   - Missing `/bin/init.elf`: Fallback to initrd recovery shell.
4. **All Virtual Tests Passed:** 7/7 tests passed in virtual testing.

---

## 4. Physical Hardware Evaluation & Blockers

Deploying this architecture to physical hardware requires four essential physical prerequisites, none of which can be met on the current test host:

### 4.1 Blocker 1: Firmware Incompatibility (Class 3 UEFI)
- **Problem:** On modern bare metal, the machine cannot boot the GRUB BIOS bootstrap code. Without initial bootloader execution, the kernel and initrd are never loaded into memory.
- **Required Fix:** A 64-bit UEFI bootloader (`BOOTX64.EFI`) built for Multiboot2 or standard Linux handover protocol (scheduled for Sprint 4).

### 4.2 Blocker 2: Storage Controller Incompatibility (No IDE / ATA PIO)
- **Problem:** The kernel's EXT2 block I/O layer issues sector reads and writes through `storage_read` and `storage_write`, which route to `ata_read_sectors` on I/O ports `0x1F0`–`0x1F7`. On modern motherboards with NVMe and AHCI, this port range is dead; reads return `0xFFFFFFFF` and writes are ignored.
- **Required Fix:** Full implementation and activation of native PCI AHCI and NVMe drivers.

### 4.3 Blocker 3: Absence of Authorized Disposable Target Disk
- **Problem:** Mandatory Safety Rules 5, 6, 7, and 8 state:
  > *"Never overwrite the user's Windows installation. Never repartition an existing personal disk. Never run destructive installer tests against an unidentified disk. Use only a disposable test disk or a dedicated test device with explicit authorization."*
- **Assessment:** The only physical disk present on the host system contains the user's Windows 11 installation and active WSL distro. Modifying or repartitioning this disk would cause catastrophic data loss. No secondary USB thumb drive or external SATA test drive has been authorized for erasure.

---

## 5. Prerequisites for Future Physical Validation

When physical validation is resumed in Sprint 4 on compatible hardware, the following protocol must be strictly observed:

1. **Hardware Selection:** Either an older PC with CSM / Legacy BIOS support and native SATA IDE emulation mode enabled, or a modern PC running Sprint 4's 64-bit UEFI bootloader.
2. **Dedicated Target Storage:** A dedicated, physically isolated USB flash drive (minimum 1 GiB) or secondary SATA SSD.
3. **Explicit Drive Authorization:**
   - Query drive serial number and model using host OS tools (`lsblk -d -o NAME,MODEL,SERIAL,SIZE`).
   - Obtain user confirmation of the target drive serial before any partition or format command.
4. **Post-Boot Persistence Audit:**
   - Boot installer to Step 18.
   - Install MBR, EXT2, kernel, initrd, and userland.
   - Cold reboot physical machine.
   - Verify BIOS boots directly to GRUB on the secondary disk.
   - Verify EXT2 mount, write `/etc/persistence_test.txt`, cold reboot again, and verify file survival.
   - Inspect disk on host with `e2fsck -fn`.

---

## 6. Subsystem Status

```
+-----------------------------------------------------------------------------------+
|                   PERSISTENT ROOT HARDWARE TEST CLASSIFICATION                    |
+-----------------------------------------------------------------------------------+
|  Architecture Design:              PASSED (Certified in Phase 2)                  |
|  Virtual Disk Persistence (QEMU):  PASSED (3/3 cold boots clean, e2fsck clean)     |
|  Failure Recovery Fallback:        PASSED (Certified in Phase 2.1)                |
|  Physical Hardware Test:           BLOCKED – PHYSICAL HARDWARE NOT AVAILABLE      |
|  Safety Rule Enforcement:          100% COMPLIANT (Host disks completely untouched)|
+-----------------------------------------------------------------------------------+
```
