# Release Artifact Inventory & Verification (Sprint 4 Phase 6.1)

## 1. Executive Overview
This document provides an independent inventory audit of the official release artifacts generated for **ELSEA OS 2.0.0-rc1**.
The release directory [`release/elsea-os-2.0.0-rc1/`](file:///home/ubuntu/myos/release/elsea-os-2.0.0-rc1/) was audited to verify file existence, file sizes, format types, and consistency with build manifests.

## 2. Inventory Audit Table

| Artifact Name | Intended Role | Architecture | File Size (Bytes) | Verification Status |
| :--- | :--- | :--- | :--- | :--- |
| `elseaos-2.0.0-rc1-x86_64-uefi.img` | Primary UEFI bootable disk image (GPT) | x86-64 | 268,435,456 (256 MiB) | **VERIFIED PRESENT** |
| `elseaos-2.0.0-rc1-i386-bios.iso` | Legacy BIOS bootable hybrid ISO (El Torito) | i386 | 30,354,944 (~29 MiB) | **VERIFIED PRESENT** |
| `BOOTX64.EFI` | Standalone UEFI bootloader executable | x86-64 | 1,129,972 (~1.1 MiB) | **VERIFIED PRESENT** |
| `kernel64.bin` | Standalone flat binary kernel payload | x86-64 | 81,988 (~80 KiB) | **VERIFIED PRESENT** |
| `kernel64.elf` | ELF64 kernel executable with debug symbols | x86-64 | 99,808 (~97 KiB) | **VERIFIED PRESENT** |
| `initrd64.tar` | 64-bit initrd archive (USTAR format) | x86-64 | 1,034,240 (~1.0 MiB) | **VERIFIED PRESENT** |
| `elsea.bin` | Authoritative 32-bit Multiboot2 kernel | i386 | 4,382,244 (~4.2 MiB) | **VERIFIED PRESENT** |
| `elsea32.bin` | Alias copy of 32-bit Multiboot2 kernel | i386 | 4,382,244 (~4.2 MiB) | **VERIFIED PRESENT** |
| `SHA256SUMS.txt` | Cryptographic checksum manifest | N/A | 540 | **VERIFIED PRESENT** |
| `RELEASE_NOTES.md` | Human-readable release documentation | N/A | 1,184 | **VERIFIED PRESENT** |

---

## 3. BIOS Kernel Naming Discrepancy Resolution

### 3.1 Defect Analysis
During Phase 6 packaging, the 32-bit kernel was copied to the release directory as `elsea32.bin`, while the internal GRUB configuration (`grub/grub.cfg` and `isodir/boot/grub/grub.cfg`) specifies:
```
menuentry "ElseaOS" {
    multiboot2 /boot/elsea.bin
    module2    /boot/initrd.tar ""
    boot
}
```
If an operator deployed `elsea32.bin` into `/boot/` on an installed system or custom boot medium, GRUB would fail with `file '/boot/elsea.bin' not found`.

### 3.2 Authoritative Resolution
1. **Authoritative Filename**: `elsea.bin` is established as the canonical filename matching the build system (`Makefile` target `elsea.bin:`), linker configuration (`src/linker.ld`), and GRUB specification (`/boot/elsea.bin`).
2. **Release Package Alignment**: Both `elsea.bin` and `elsea32.bin` are provided in the release directory as bitwise identical files (`cmp` returns 0, identical SHA256 `ec96358556...`).
3. **Manifest Alignment**: Both filenames are registered in `SHA256SUMS.txt`.

