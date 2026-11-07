# ELSEA OS 2.0.0-rc1 Release Notes
## Dual-Boot Architecture (UEFI x86-64 + Legacy BIOS i386)

### Highlights
- **Dual-Boot Release**: First unified release candidate supporting independent UEFI x86-64 and Legacy BIOS i386 boot architectures.
- **Native 64-Bit Desktop**: Full LVGL v8.3.11 graphical compositor with 5 simultaneous interactive windows.
- **Persistent Storage**: Robust native EXT2 root filesystem support with verified power-cycle persistence.
- **Privilege Hardening**: Strict Ring 3 user isolation, canonical memory validation, and coordinate overflow protections.
- **Performance Optimized**: 64-bit quadword memory operations and contiguous scanline blitting.

### Release Artifacts & Verification
- `elseaos-2.0.0-rc1-x86_64-uefi.img`: GPT UEFI bootable image (256 MB)
- `elseaos-2.0.0-rc1-i386-bios.iso`: GRUB 2 BIOS hybrid ISO (~30 MB)
- `BOOTX64.EFI`: Standalone 64-bit UEFI boot application
- `kernel64.bin` / `kernel64.elf`: 64-bit Long Mode kernel payload
- `elsea32.bin`: 32-bit Multiboot2 kernel payload
- `SHA256SUMS.txt`: Checksum verification manifest

### Classification
**QEMU-CERTIFIED RELEASE CANDIDATE – PHYSICAL HARDWARE VALIDATION PENDING.**

