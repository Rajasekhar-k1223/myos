# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 10
# Cryptographic Artifact Manifest & Image Integrity Verification

## 1. Scope & Verification Purpose

This manifest documents the cryptographic SHA-256 digests of all binaries, system images, bootloader components, verification harnesses, and graphical evidence artifacts produced during Sprint 7 Phase 2.1.

## 2. Cryptographic Hash Table

| Artifact Path | Format / Type | Description | SHA-256 Digest |
|---|---|---|---|
| `uefi_disk.img` | GPT Disk Image (256MB) | Complete bootable disk with ESP (FAT32) and persistent root (EXT2) | `6f85b54a381a3c650c39d91c97082361c4a4489f9bcc3a5526227c1740925063` |
| `kernel64.bin` | Flat Raw Binary | 64-bit UEFI Long Mode kernel with hardened ACPI & power management | `1090e35bdaaed69dc6eec49e5827b5c4f6ef1dd5466dce42df4fb98f051acfe7` |
| `kernel64.elf` | ELF64 Executable | Debug and symbol payload for 64-bit kernel | `77e163b638320461af31b6959aebb9d2ebcc95c478543a55eef8b7c41d4554ed` |
| `src/uefi/BOOTX64.EFI` | PE32+ (x86-64) EFI App | UEFI Stage 1 Bootloader with ACPI RSDP discovery and memory mapping | `d29016746fa76e26d314f1c0e65a1c21068ee3c8c915d269be5e7936e4c9e326` |
| `initrd64.tar` | USTAR Archive | Initial RAM disk containing root binaries, tests, and configuration | `c6664f5eb1a3be17c840ae6184b9d45e369edeaeec1dbf4f1e2c9ce6a8074520` |
| `test_sprint7_phase2_1_acpi_hardening.py` | Python 3 Harness | 49-item automated test and certification suite | `6d8363c328757d884dbdc8af1f23f368dfd6c9b1494fd071b54ecde93eb8e43f` |
| `reports/sprint7-phase2-1/evidence/uefi_desktop_sprint7_p21.png` | PNG Image (1280x800) | Live graphical desktop capture with Power controls and window manager | `2964a3a1e984a456295d4cbc9f4703ab405ad2c7adcef60e92fa1378a3a1e43f` |

## 3. Preservation & Verification Command

To verify the integrity of the release artifacts against this manifest:
```bash
sha256sum -c << 'EOF'
6f85b54a381a3c650c39d91c97082361c4a4489f9bcc3a5526227c1740925063  uefi_disk.img
1090e35bdaaed69dc6eec49e5827b5c4f6ef1dd5466dce42df4fb98f051acfe7  kernel64.bin
77e163b638320461af31b6959aebb9d2ebcc95c478543a55eef8b7c41d4554ed  kernel64.elf
d29016746fa76e26d314f1c0e65a1c21068ee3c8c915d269be5e7936e4c9e326  src/uefi/BOOTX64.EFI
c6664f5eb1a3be17c840ae6184b9d45e369edeaeec1dbf4f1e2c9ce6a8074520  initrd64.tar
6d8363c328757d884dbdc8af1f23f368dfd6c9b1494fd071b54ecde93eb8e43f  test_sprint7_phase2_1_acpi_hardening.py
2964a3a1e984a456295d4cbc9f4703ab405ad2c7adcef60e92fa1378a3a1e43f  reports/sprint7-phase2-1/evidence/uefi_desktop_sprint7_p21.png
EOF
```
