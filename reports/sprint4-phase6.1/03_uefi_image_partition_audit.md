# UEFI Disk Image Partition & Filesystem Audit (Sprint 4 Phase 6.1)

## 1. Overview
This report documents the structural partition table and filesystem audit of the primary UEFI release image:
`release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-x86_64-uefi.img`

## 2. Partition Table Geometry & Header Verification
The image was analyzed using `fdisk -l` and `sfdisk -d`:
- **Image Size**: 268,435,456 bytes (256 MiB, exactly 524,288 sectors).
- **Partition Scheme**: GUID Partition Table (GPT).
- **Logical / Physical Sector Size**: 512 bytes / 512 bytes.
- **Disk GUID**: `0D1240CB-6670-47F9-B64B-49602517B1DD`.

### 2.1 Partition Layout

| Partition Number | Start LBA | End LBA | Total Sectors | Size | Partition Type & GUID | Filesystem Format |
| :---: | :---: | :---: | :---: | :---: | :--- | :--- |
| **Partition 1 (ESP)** | 2048 | 133119 | 131,072 | 64 MiB | `C12A7328-F81F-11D2-BA4B-00A0C93EC93B` (EFI System) | FAT32 (MS-DOS) |
| **Partition 2 (Root)**| 133120 | 513119 | 380,000 | 185.5 MiB | `0FC63102-686E-4444-A442-A40EABF692E6` (Linux Filesystem)| Native EXT2 |

- Alignment: Partition 1 begins exactly at sector 2048 (1 MiB alignment standard).
- Contiguity: Partition 2 immediately follows Partition 1 at LBA 133120 with zero overlap and zero unallocated gaps.
- Backup Header: Secondary GPT header correctly placed at LBA 524255 (end of disk).

---

## 3. EFI System Partition (ESP) File Verification
Extracting Partition 1 (LBA 2048..133119) and analyzing via `mdir`:
- `startup.nsh`: Automatic fallback startup script instructing UEFI shell to execute `\EFI\BOOT\BOOTX64.EFI`.
- `::/EFI/BOOT/BOOTX64.EFI` (1,129,972 bytes): The authoritative UEFI 2.x boot application.
- `::/EFI/BOOT/KERNEL64.BIN` & `::/EFI/ELSEA/KERNEL64.BIN` (81,988 bytes): Verified bitwise identical 64-bit kernel payloads.
- `::/EFI/BOOT/INITRD.TAR` & `::/EFI/ELSEA/INITRD.TAR` (1,034,240 bytes): Verified initrd archives containing emergency recovery utilities.

---

## 4. Persistent EXT2 Root Partition Verification
Extracting Partition 2 (LBA 133120..513119) and running host `e2fsck -fn`:
```
Pass 1: Checking inodes, blocks, and sizes
Pass 2: Checking directory structure
Pass 3: Checking directory connectivity
Pass 4: Checking reference counts
Pass 5: Checking group summary information
elseaos: 42/47616 files (0.0% non-contiguous), 7985/190000 blocks
Exit code: 0
```
- Inode & Block Consistency: Clean, 0 errors, exit code 0.
- Root Directory Contents: Verified `/bin`, `/sbin`, `/etc`, `/var`, `/home`, `/tmp`, `/dev`, `/proc`, `/sys`.
- Userspace Binaries in `/bin`:
  - `init64.elf` (PID 1 supervisor)
  - `sh64.elf` (CLI rescue shell)
  - `desktop64.elf` (LVGL v8.3.11 graphical compositor)
  - `test_gfx_sec64.elf` (Ring 3 security audit suite)
  - `init.elf` (32-bit legacy fallback)

