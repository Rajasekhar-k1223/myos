# Unified Dual-Boot Build System Architecture (Sprint 4 Phase 6)

## 1. Overview
ELSEA OS provides a unified build and release orchestration system that independently compiles, links, packages, and tests both target architectures:
1. **UEFI x86-64 Long Mode**: 64-bit freestanding kernel, UEFI boot application, 64-bit userspace binaries, LVGL v8.3.11 compositor, and GPT/FAT32/EXT2 disk image.
2. **Legacy BIOS i386 Protected Mode**: 32-bit freestanding kernel, GRUB 2 BIOS bootloader, 32-bit userspace ELF applications, and MBR/EXT2 bootable ISO.

## 2. Toolchain and Compilation Segregation

| Parameter | UEFI x86-64 Subsystem | Legacy BIOS i386 Subsystem |
| :--- | :--- | :--- |
| **Compiler Target** | `gcc -m64` | `gcc -m32` |
| **Code Model** | `-mcmodel=kernel -mno-red-zone` | `-m32 -march=i686` |
| **Freestanding Flags** | `-ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic` | `-ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic` |
| **Linker Target** | `ld -m elf_x86_64` | `ld -m elf_i386` |
| **Kernel Linker Script**| `src/arch/x86_64/boot/linker64.ld` (Higher-half `0xFFFF800000100000ULL`) | `src/linker.ld` (Physical `0x00100000`) |
| **Userspace Linker** | `src/user64/user64.ld` (`0x0000000000400000ULL`) | Standard 32-bit ELF user layout |
| **Boot Application** | `objcopy --target efi-app-x86_64` | `grub-mkrescue` (i386-pc hybrid ISO) |
| **Output Media** | `uefi_disk.img` (GPT disk with ESP + EXT2) | `elsea.iso` (El Torito hybrid ISO) + `disk.img` |

## 3. Makefile Targets & Invocation Interface

The build orchestration provides standard top-level phony targets:
- `make clean`: Cleans all intermediate object files, temporary directories, kernels, bootloaders, and test disk images across both architectures.
- `make build-uefi`: Compiles 64-bit kernel (`kernel64.bin`), compiles UEFI bootloader (`BOOTX64.EFI`), builds 64-bit userspace (`init64.elf`, `desktop64.elf`, etc.), builds `initrd64.tar`, and formats `uefi_disk.img`.
- `make build-bios`: Compiles 32-bit kernel (`elsea.bin`), builds 32-bit userspace binaries, builds `initrd.tar`, and generates bootable `elsea.iso` and `disk.img`.
- `make build-all`: Orchestrates independent generation of both UEFI and BIOS artifacts.
- `make test-uefi`: Executes the automated UEFI test suite (`test_sprint4_phase6.py --mode uefi`).
- `make test-bios`: Executes the 32-bit persistent root test suite (`test_persistent_root.py`).
- `make test-all`: Runs both test suites sequentially, verifying zero regressions across architectures.
- `make release`: Generates release directory `release/elsea-os-2.0.0-rc1/`, packages all kernels, bootloaders, images, manifests, and generates verified SHA256 checksums.

## 4. Safety Guarantees & Host Protection
- Zero Host Disk Modification: All image generation operates strictly on local loopback image files (`uefi_disk.img`, `disk.img`, `elsea.iso`) using `dd`, `mke2fs`, `debugfs`, and `mcopy`. No host partitions or devices (`/dev/sd*`, `/dev/nvme*`) are ever touched.
- Cross-Contamination Prevention: Separate build rules and distinct object file paths (`src/arch/x86_64/` vs `src/`) guarantee that 32-bit and 64-bit object files cannot be cross-linked.

