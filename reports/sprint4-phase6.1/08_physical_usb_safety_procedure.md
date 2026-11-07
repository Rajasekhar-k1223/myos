# Physical Hardware & USB Flashing Safety Procedure (Sprint 4 Phase 6.1)

## 1. Safety Principles & Host Disk Protection Rules
> [!CAUTION]
> **CRITICAL DATA INTEGRITY WARNING**:
> Never flash, repartition, or format internal storage drives (`/dev/nvme0n1`, `/dev/sda`, `/dev/sdb`) containing the host operating system (e.g., Windows 11, Linux, macOS).
> Flashing ELSEA OS must **only** be performed on dedicated, removable USB flash storage after explicit user confirmation.

## 2. Removable USB Device Identification & Safety Protocol

Before performing any write operation to external media, the operator or script must execute this multi-layer verification:

### Step 1: Query Removable Block Devices
```bash
lsblk -d -o NAME,SIZE,MODEL,TRAN,RM,HOTPLUG,ROTA
```
- Verify that `TRAN` is `usb`.
- Verify that `RM` (Removable) is `1`.
- Verify that `SIZE` matches the physical capacity of the intended USB flash drive (e.g. 8GB, 16GB, 32GB).
- Confirm that the drive does **not** contain host boot partitions (e.g. Windows C:, BitLocker, or host root `/`).

### Step 2: Validate Target Against System Blacklist
The following device nodes are **strictly forbidden** and must be rejected:
- `/dev/nvme*` (Internal NVMe SSDs)
- Host root mount devices (`findmnt / -n -o SOURCE`)
- Host boot mount devices (`findmnt /boot -n -o SOURCE` or `findmnt /boot/efi -n -o SOURCE`)

### Step 3: Require Operator Interactive Confirmation
Print the target device's details and require typing the full device node name:
```text
Target Device: /dev/sdX [Model: Sandisk Cruzer, Size: 14.9G, Bus: USB]
WARNING: All existing data on /dev/sdX will be permanently overwritten.
Type 'CONFIRM /dev/sdX' to proceed:
```

---

## 3. Flashing & Verification Procedure

### Procedure A: Modern UEFI x86-64 Hardware (GPT / ESP)
1. Write the verified UEFI release image:
   ```bash
   sudo dd if=release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-x86_64-uefi.img of=/dev/sdX bs=4M conv=fsync status=progress
   ```
2. Verify partition layout:
   ```bash
   sudo gdisk -l /dev/sdX
   ```
   Confirm Partition 1 (ESP) is type `EF00` (64MB) and Partition 2 is type `8300` (185MB).
3. Read-back SHA256 checksum check on written blocks:
   ```bash
   sudo head -c 268435456 /dev/sdX | sha256sum
   ```
   Compare output to `32a70e1e5e...`.

### Procedure B: Legacy BIOS / CSM Compatible Hardware (Hybrid ISO)
1. Write the verified hybrid BIOS ISO image:
   ```bash
   sudo dd if=release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-i386-bios.iso of=/dev/sdX bs=4M conv=fsync status=progress
   ```
2. Confirm El Torito hybrid MBR:
   ```bash
   sudo fdisk -l /dev/sdX
   ```

---

## 4. Bare-Metal Boot Instructions

### A. Booting on UEFI Machine
1. Insert flashed USB drive into target test machine (avoiding USB hubs).
2. Power on and press Firmware Boot Menu key (F11, F12, Esc, or F8 depending on motherboard).
3. In UEFI BIOS Setup:
   - Ensure **Secure Boot** is **Disabled** (ELSEA OS uses custom unsigned bootloader).
   - Ensure **Legacy USB Support** is **Enabled** (for PS/2 keyboard/mouse emulation).
4. Select `UEFI: <USB Drive Name>` from boot list.

### B. Booting on Legacy BIOS Machine
1. Power on and enter BIOS Setup.
2. Set Boot Mode to **Legacy / CSM**.
3. Select USB-HDD or the specific USB flash drive model.

