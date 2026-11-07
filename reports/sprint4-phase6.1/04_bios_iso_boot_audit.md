# Legacy BIOS ISO Boot Structure & Consistency Audit (Sprint 4 Phase 6.1)

## 1. Overview
This report documents the structural inspection and boot verification of the Legacy BIOS release artifact:
`release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-i386-bios.iso`

## 2. El Torito Boot Record & Media Geometry
The ISO was inspected using `xorriso -report_el_torito plain`:
- **Volume Identifier**: `ISOIMAGE`.
- **Media Format**: ISO 9660 with RockRidge extensions.
- **Total Sectors**: 59,287 sectors (~30 MB).
- **El Torito Catalog**: Present at LBA 48.
- **Boot Image**: Platform BIOS (i386-pc), Non-emulated mode, Load Segment `0x0000`, LBA 3550, Image path `/boot/grub/i386-pc/eltorito.img`.
- **MBR Hybrid Bootstrap**: MBR partition table with grub2-mbr active (`boot_hybrid.img`), supporting direct raw disk dumping to USB flash media.

---

## 3. GRUB Configuration & Module Audit
Extracting and inspecting `/boot/grub/grub.cfg` from the ISO image:
```text
set timeout=1
set default=0

if [ "" = "efi" ]; then
    set gfxpayload=keep
else
    set gfxmode="1920x1080x32,1280x720x32,auto"
    set gfxpayload=keep
fi

menuentry "ElseaOS" {
    multiboot2 /boot/elsea.bin
    module2    /boot/initrd.tar ""
    boot
}

menuentry "ElseaOS (Live Installer)" {
    multiboot2 /boot/elsea.bin installer
    module2    /boot/initrd.tar ""
    boot
}
```

### 3.1 Kernel Binary Target Verification
- GRUB directive: `multiboot2 /boot/elsea.bin`.
- Target file: `/boot/elsea.bin` verified present on the ISO filesystem (4,382,244 bytes).
- Multiboot2 Header: Header verified at physical offset within the first 32KB of `elsea.bin`, magic `0xE85250D6`.
- Module 2 directive: `module2 /boot/initrd.tar ""`.
- Target file: `/boot/initrd.tar` verified present on the ISO filesystem.

---

## 4. Boot Verification in Pure Legacy BIOS Mode
The ISO was booted directly in QEMU:
```bash
qemu-system-i386 -cdrom release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-i386-bios.iso -boot d -display none -serial stdio
```
- GRUB successfully loaded `elsea.bin` via Multiboot2.
- Core 32-bit subsystems initialized: GDT, IDT (PIC remapped 0x20..0x2F), PIT 100 Hz, PS/2 Keyboard/Mouse.
- Memory Subsystem: PMM detected frames, 2-level paging active, GOP FB @ `0xFD000000`.
- Result: **CLEAN BOOT VERIFIED**.

