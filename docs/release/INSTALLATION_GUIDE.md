# ELSEA OS – Installation Guide

---

## 1. Preparing Installation Media

The official installer ISO (`elsea-os-rc1.iso`, ~116 MiB) is a hybrid bootable medium compatible with standard virtual machine CD-ROM emulators and physical USB flash drives.

### Writing to USB (Linux):
```bash
sudo dd if=elsea-os-rc1.iso of=/dev/sdX bs=4M status=progress oflag=sync
```
*(Replace `/dev/sdX` with your target USB block device).*

---

## 2. Booting the Installer

1. Configure machine firmware to boot via **Legacy BIOS (CSM enabled)**.
2. Ensure at least **512 MiB** of target storage space is available.
3. Select the ELSEA OS installation medium in the boot menu.
4. The system boots directly into the 1024 $\times$ 768 graphical installation environment.

---

## 3. Step-by-Step Installation Flow

1. **Step 0 – Language Selection**: Choose preferred interface language and keyboard mapping.
2. **Step 1 – Keyboard Layout**: Select primary keyboard mapping.
3. **Step 2 – License Agreement**: Review and accept open-source license terms.
4. **Step 3 – System Readiness**: Automatic hardware audit (CPU, memory, storage presence).
5. **Step 4 – Network Configuration**: DHCP or manual static IP configuration.
6. **Step 5 – Storage Device Selection**: Select target drive (`/dev/sda`, `/dev/sdb`, etc.).
7. **Step 6 – Partition Scheme**: Review MBR partition layout (1 MiB alignment, Start LBA 2048).
8. **Step 7 – Installation Type**: Clean install or custom layout.
9. **Step 8 – Package Selection**: Choose core system packages and desktop utilities.
10. **Step 9 – User Account Creation**: Set administrator username and credentials.
11. **Step 10 – Time Zone & Clock**: Configure regional timezone and RTC synchronizer.
12. **Step 11 – Theme Customization**: Select desktop visual theme (Dark Aurora, Cyberpunk Neon, Clean Light, Apple Glass).
13. **Step 12 – Accessibility Options**: Configure high-contrast fonts and cursor scaling.
14. **Step 13 – Security Settings**: Firewall, password hashing, and user privilege policies.
15. **Step 14 – Hardware Diagnostics**: Test VESA framebuffer and storage read/write performance.
16. **Step 15 – AI Assistant Preferences**: Optional local/remote AI integration settings.
17. **Step 16 – Privacy & Telemetry**: Configure diagnostic reporting and telemetry levels.
18. **Step 17 – Summary & Final Authorization**: Review summary cards; confirm the two-level modal authorization.
19. **Step 18 – Installation Execution**: Real-time non-blocking partitioning, formatting, and file deployment.
20. **Step 19 – Complete & First Boot**: Verified deployment summary; confirm restart and remove media.

---

## 4. Post-Installation First Boot

1. Remove the installation ISO or USB drive.
2. Reboot the computer.
3. SeaBIOS reads the installed MBR on sector 0.
4. GRUB loads the kernel Multiboot image (`/boot/elsea.bin`) and RAM disk (`/boot/initrd.tar`).
5. ELSEA OS desktop initializes at 1024 $\times$ 768 resolution.

