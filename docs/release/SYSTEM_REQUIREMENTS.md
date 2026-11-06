# ELSEA OS – System Requirements (RC-1)

---

## 1. Minimum System Requirements

- **Processor**: x86-compatible CPU (Pentium Pro / Pentium II / Pentium 4 / AMD Athlon or newer) with 32-bit protected mode and x87 FPU support.
- **System Memory (RAM)**: 512 MiB minimum (2048 MiB recommended for multi-window desktop compositing).
- **Firmware**: Legacy BIOS or UEFI with Compatibility Support Module (CSM) enabled.
- **Storage Device**: 512 MiB minimum raw disk capacity (IDE/ATA, SATA/AHCI, or NVMe).
- **Display**: VESA VBE 2.0+ compatible graphics card capable of 1024 $\times$ 768 $\times$ 32 bpp linear framebuffer.
- **Input**: PS/2 or USB legacy-emulated Keyboard and Mouse.

---

## 2. Recommended Virtual Machine Configuration (QEMU)

```bash
qemu-system-i386 \
    -m 2048M \
    -smp 4 \
    -cdrom elsea-os-rc1.iso \
    -drive file=target_disk.img,format=raw,index=0,media=disk \
    -boot d \
    -vga std
```

---

## 3. Storage Footprint Breakdown

| Subsystem Component | Minimum Allocated | Actual Footprint | Headroom (512 MB disk) |
|---|:---:|:---:|:---:|
| **MBR & Post-MBR Gap** | 1 MiB (2048 sectors) | 155 KiB (304 sectors) | 1,744 sectors |
| **Ext2 Filesystem Partition** | 511 MiB | 119 MiB used | 392 MiB free space |
| **Multiboot Kernel Image** | 8 MiB reserved | 4.3 MiB | 3.7 MiB |
| **System Initrd Archive** | 128 MiB reserved | 106.6 MiB | 21.4 MiB |
| **System Configurations** | 1 MiB reserved | 300 bytes | > 99.9% free |

