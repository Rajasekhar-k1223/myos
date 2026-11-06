# ELSEA OS – Release Candidate 1 (RC-1) Manifest

**Version:** 1.0.4 RC-1  
**Build Date:** 2026-11-05  
**Target:** i386-pc Legacy BIOS  
**Architecture:** 32-bit Protected Mode  
**Git Branch:** `release/elsea-os-rc1`  
**Base Commit:** `acad8c7`  

---

## Release Artifacts & Checksums

| File | Size (Bytes) | SHA-256 Checksum | Description |
|---|:---:|:---:|---|
| `elsea-os-rc1.iso` | 121,356,288 | `81a885fa1188db32be9f946176a9f5d2a570545d990ae56509d8853aa314d9be` | Compact hybrid bootable installer ISO |
| `boot/elsea.bin` | 4,348,944 | `d8fa00f8273aeb5aaba70c30d3c05fea69073ab3cc9c43e62d2413d2dd2967d2` | Multiboot2 32-bit ELF kernel image |
| `boot/initrd.tar` | 111,753,728 | `604d4177ad9f49b8a94a3efdd45ece5e4a3f1476a46542a81a443c869068c0c0` | Base system archive and userland applications |

---

## Toolchain Verification

- **Compiler**: GCC 13.3.0 (`gcc -m32 -ffreestanding -O0 -g -Wall -Wextra`)
- **Linker**: GNU ld 2.42 (`ld -m elf_i386 -nostdlib -no-pie`)
- **ISO Generator**: xorriso 1.5.6 / grub-mkrescue 2.12-1ubuntu7.3
- **Tested Target**: QEMU i386 / PC Compatible
