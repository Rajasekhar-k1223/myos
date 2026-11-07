# Release Artifact Manifest & Verification (Sprint 4 Phase 6)

## 1. Release Package Identification
- **Release Name**: ELSEA OS Dual-Boot Release Candidate 1
- **Release Version**: `2.0.0-rc1`
- **Release Target**: `release/elsea-os-2.0.0-rc1/`
- **Build Timestamp**: 2026-11-06T17:08:08Z
- **Active Git Commit**: `ef8194c` (Branch: `feature/elsea-sprint4-phase6-integration`)
- **Frozen RC-1 Baseline**: `release/elsea-os-rc1` (Commit: `1c8ab53`, Untouched)

---

## 2. Release Artifacts & Checksums

| Artifact Filename | Target Architecture | Format & Purpose | File Size | SHA-256 Checksum |
| :--- | :--- | :--- | :--- | :--- |
| `elseaos-2.0.0-rc1-x86_64-uefi.img` | UEFI x86-64 | GPT disk image with EFI System Partition (FAT32) & Persistent Root Partition (EXT2) | 268,435,456 B (256 MB) | `b8872d351cd4e1dae09bbe784289c8b10593cc85375af324c4dac84375f39ceb` |
| `elseaos-2.0.0-rc1-i386-bios.iso` | Legacy BIOS i386 | El Torito hybrid bootable ISO with GRUB 2 & 32-bit Multiboot2 kernel | 30,354,944 B (~30 MB) | `7199516c2f9d0917aeff9cf2c340f6e9eb1844be197cb84b49ac9da85007310b` |
| `BOOTX64.EFI` | UEFI x86-64 | Native 64-bit UEFI application bootloader | 2,756,608 B (~2.7 MB) | `be587d5399ce7b161b5e7641aee0b8dfc3e94f87ddc2ef891e6ceabfa2ff50ff` |
| `kernel64.bin` | UEFI x86-64 | Standalone flat binary 64-bit kernel payload | 184,832 B (180 KB) | `759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847` |
| `kernel64.elf` | UEFI x86-64 | ELF64 kernel executable with debug symbols | 225,592 B (220 KB) | `935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683` |
| `initrd64.tar` | UEFI x86-64 | USTAR RAM disk containing 64-bit init, shell, desktop, and security tests | 2,498,560 B (~2.4 MB) | `04a1ba2be4be6b3d4892cc8fa901d99222bc1dac4f483f93e539d76bfe080630` |
| `elsea32.bin` | Legacy BIOS i386 | 32-bit Multiboot2 kernel executable | 2,959,968 B (~2.9 MB) | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` |
| `SHA256SUMS.txt` | Universal | Cryptographic verification manifest of all artifacts | 540 B | Generated via `sha256sum *` |

---

## 3. QEMU Reproduction Instructions

### UEFI Boot Execution
```bash
qemu-system-x86_64 -bios /usr/share/ovmf/OVMF.fd \
    -drive file=release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-x86_64-uefi.img,format=raw,index=0,media=disk \
    -net none -serial stdio -vga std
```

### Legacy BIOS Boot Execution
```bash
qemu-system-i386 -m 2048M \
    -cdrom release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-i386-bios.iso \
    -drive file=disk.img,format=raw,index=0,media=disk \
    -serial stdio -vga std
```

