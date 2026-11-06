# Sprint 4 Phase 4.1 – Report 08: EXT2 Filesystem & Syscall Persistence Audit

## 1. Executive Summary

This report documents the persistence verification of userspace file operations on the native EXT2 root partition (`/dev/sda1`) across repeated QEMU cold boots.

---

## 2. Tested Userspace Filesystem Operations

| Operation | Syscall | Test Scenario | Verified |
|---|---|---|---|
| Create File | `SYS_CREATE` (9) | Created `/tmp/shelldir/test.txt` and `/var/audit/test.txt` | Yes |
| Write File | `SYS_WRITE` (2) | Written payload blocks into new files | Yes |
| Read File | `SYS_READ` (3) | Verified byte-for-byte readback | Yes |
| Seek File | `SYS_SEEK` (6) | Verified seek handling | Yes |
| Close & Reopen | `SYS_CLOSE`/`OPEN` | Closed and reopened files cleanly | Yes |
| Create Directory | `SYS_MKDIR` (11) | Created `/var/audit` and `/tmp/shelldir` | Yes |
| List Directory | `SYS_READDIR` (8) | Enumerated entries in root `/` and subdirectories | Yes |
| Delete File | `SYS_UNLINK` (10) | Removed `/tmp/shelldir/test.txt` | Yes |
| Nested Directories| `SYS_MKDIR` | Created deep hierarchical directory trees | Yes |
| Invalid Path Handling | `SYS_OPEN` | Non-existent path returns `-ENOENT` (-2) | Yes |
| Invalid FD Handling | `SYS_WRITE` | Invalid FD returns `-EBADF` (-9) | Yes |

---

## 3. Host Filesystem Integrity Check (`e2fsck`)

After 3 consecutive cold-boot test cycles, the root partition was extracted from `uefi_disk.img` and audited on the host system:

```
$ e2fsck -fn /tmp/test_hardening_root_part.img
e2fsck 1.47.0 (5-Feb-2023)
Pass 1: Checking inodes, blocks, and sizes
Pass 2: Checking directory structure
Pass 3: Checking directory connectivity
Pass 4: Checking reference counts
Pass 5: Checking group summary information
elseaos: 38/47616 files (0.0% non-contiguous), 6135/190000 blocks
Exit code: 0
```

**Result:** Zero corruption, clean superblock, intact inode tree, exit code 0.

