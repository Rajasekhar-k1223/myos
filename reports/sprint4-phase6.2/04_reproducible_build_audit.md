# Reproducible Build Audit & Toolchain Verification (Sprint 4 Phase 6.2)

## 1. Overview
This report documents an independent build reproduction experiment conducted in a clean temporary directory (`/tmp/repro_audit/`) to verify artifact determinism, record toolchain versions, and classify release component reproducibility.

## 2. Host Build Environment & Toolchain Specification

| Toolchain Component | Version String | Host Architecture & Distribution |
| :--- | :--- | :--- |
| **C Compiler (`gcc`)** | `13.3.0` (Ubuntu 13.3.0-6ubuntu2~24.04.1) | x86_64 Linux |
| **Linker (`ld`)** | `GNU ld 2.42` (GNU Binutils for Ubuntu) | x86_64 ELF & i386 ELF |
| **Assembler (`as` / `gcc`)** | `GNU assembler 2.42` | x86_64 & i386 |
| **GRUB Boot Tools** | `grub-mkrescue (GRUB) 2.12-1ubuntu7.3` | i386-pc module payload |
| **ISO Generator (`xorriso`)**| `xorriso 1.5.6` (libburnia project) | ISO 9660 / RockRidge / El Torito |
| **Partitioning (`sfdisk`)** | `util-linux 2.39.3` | GPT disk partitioning |
| **FAT Formatter (`mtools`)** | `mtools 4.0.43` | FAT32 filesystem creation |
| **EXT2 Formatter (`e2fsprogs`)**| `mke2fs 1.47.0 (5-Feb-2023)` | 1KB block, 32K inode EXT2 |
| **Archiver (`tar`)** | `GNU tar 1.35` | POSIX USTAR archive |

### Compilation Flags & Environment
- 64-Bit Kernel Flags: `-m64 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -mno-red-zone -mcmodel=kernel -fno-pie -fno-pic -fno-stack-protector -Isrc -Isrc/shared`
- 32-Bit Kernel Flags: `-m32 -std=gnu99 -ffreestanding -O0 -g -Wall -Wextra -Isrc -Isrc/storage -Isrc/installer_engine -Ilvgl -fno-pie -fno-pic -fno-stack-protector`
- 64-Bit Userspace Flags: `-m64 -ffreestanding -fno-builtin -fno-stack-protector -O2 -fno-pie -fno-pic`

---

## 3. Independent Rebuild & Classification Matrix

| Artifact | Classification | Verification Evidence |
| :--- | :---: | :--- |
| `kernel64.bin` | **Bit-for-bit reproducible** | Rebuilding object files and relinking yields identical hash `759e77424c62...` across all 3 independent builds. |
| `kernel64.elf` | **Bit-for-bit reproducible** | Rebuilding yields identical hash `935b0878d11de307...`. |
| `elsea.bin` / `elsea32.bin` | **Bit-for-bit reproducible** | Object files and kernel binary yield identical hash `ec96358556e9...`. |
| `initrd64.tar` | **Functionally equivalent, non-deterministic timestamps** | Internal binaries are 100% bit-for-bit identical; differences isolated strictly to USTAR header mtime octal fields. |
| `BOOTX64.EFI` | **Functionally equivalent, non-deterministic embedded tar & PE header** | Embedded `.incbin` of `initrd64.tar` and PE TimeDateStamp header cause hash drift; code segment is identical. |
| `elseaos-2.0.0-rc1-x86_64-uefi.img` | **Functionally equivalent, non-deterministic partition UUIDs** | Boot functionality and filesystem contents are identical; `sfdisk` GPT GUID and `mke2fs` UUID generation introduce hash differences. |
| `elseaos-2.0.0-rc1-i386-bios.iso` | **Functionally equivalent, non-deterministic ISO creation time** | ISO directory tree and kernel payload are identical; `xorriso` Primary Volume Descriptor creation date causes hash drift. |

---

## 4. Conclusion
The compilation stage of ELSEA OS is **100% bit-for-bit deterministic**. Packaging variance is confined strictly to timestamp headers and random UUID generators inherent to standard unpinned `tar`, `sfdisk`, and `xorriso` commands.
