# ELSEA OS – Sprint 5 Phase 9.1: Report 01
# Operator Preparation & Disposable Media Safety Protocols

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Family 6, Model 197, Stepping 2)  
**Safety Mandate:** STRICT NON-DESTRUCTIVE ISOLATION – ZERO INTERNAL DISK WRITES  

---

## 1. Objective & Scope

This document establishes the operator preparation protocol and safety requirements for conducting physical bare-metal UEFI validation of ELSEA OS on the Intel Core Ultra 7 255H computer.

The physical execution is an **operator-assisted validation exercise**. The host machine contains an internal NVMe SSD hosting Microsoft Windows 11 and user data. Under no circumstances may ELSEA OS, the bootloader, the operator scripts, or any command attempt to write, repartition, format, or install a bootloader onto the internal Windows drive.

---

## 2. Operator Equipment Checklist

Prior to physical boot testing, the operator must assemble and verify the following equipment:

1. **Target Computer:**
   - Intel Core Ultra 7 255H computer (Arrow Lake-H / Meteor Lake platform).
   - UEFI Class 3 firmware (no Legacy BIOS CSM).
   - Built-in display panel or external HDMI/DisplayPort monitor.
   - At least one accessible USB 3.0/3.2 Type-A or Type-C port.
2. **Dedicated Disposable Boot Media:**
   - One external USB 3.0/3.2 Flash Drive ($\ge 4\text{ GB}$).
   - **Condition:** Dedicated, expendable media containing NO critical data.
3. **Optional External Input Peripherals:**
   - One external USB wired keyboard.
   - One external USB wired mouse.
   - (Recommended because modern laptop internal keyboards and trackpads are frequently routed over Intel Serial IO I2C/SPI rather than standard USB xHCI).

---

## 3. Storage Drive Identification & Anti-Destruction Rules

### 3.1 Strict Device Selection Safeguards
To guarantee that the host computer's internal Windows disk is never targeted:

> [!CAUTION]
> **NEVER ASSUME DISK NUMBERS OR DRIVE LETTERS:**
> - Never assume that "Disk 1" or "Drive D:" is the USB flash drive.
> - Never execute blind automated formatting commands (such as `diskpart clean` or `dd if=... of=/dev/sdX`).
> - Always manually cross-reference the physical device **Model Name** (e.g. "SanDisk Ultra", "Kingston DataTraveler") and **Capacity** (e.g. 14.8 GB or 29.8 GB) before initiating any flashing procedure.

### 3.2 Verification Procedure via Windows Host Tools
Before flashing the bootable image, the operator should inspect all attached drives using non-destructive Windows PowerShell queries:

```powershell
# Safe Read-Only Disk Inventory Query
Get-Disk | Select-Object Number, FriendlyName, OperationalStatus, Size, PartitionStyle, BusType
```

**Expected Telemetry Differentiation:**
- **Internal Windows Drive:**
  - `BusType`: `NVMe`
  - `FriendlyName`: High-speed PCIe SSD (e.g. *Micron 2400*, *Samsung PM9A1*, *WD SN740*, or *SK hynix*)
  - `Size`: $512\text{ GB}$ to $2\text{ TB}$
  - `PartitionStyle`: `GPT` (contains Windows EFI System Partition, C: partition, Recovery partition)
  - **ACTION:** **DO NOT TOUCH.**
- **Disposable USB Flash Drive:**
  - `BusType`: `USB`
  - `FriendlyName`: USB Flash Drive model
  - `Size`: $4\text{ GB}$ to $64\text{ GB}$
  - **ACTION:** Authorized for image writing once confirmed.

---

## 4. USB Flashing Procedure (Rufus / balenaEtcher)

The operator must write the verified `uefi_disk.img` release image onto the disposable USB drive using an interactive graphical utility with built-in drive protection:

### 4.1 Image File Location & Hash Verification
The authoritative disk image is located at:
- WSL2 Path: `/home/ubuntu/myos/uefi_disk.img`
- Windows File Explorer Network Path: `\\wsl$\Ubuntu\home\ubuntu\myos\uefi_disk.img`
- Image File Size: `268,435,456 bytes` ($256\text{ MB}$)
- **Mandatory Pre-Flash Checksum:**
  ```powershell
  Get-FileHash -Algorithm SHA256 \\wsl$\Ubuntu\home\ubuntu\myos\uefi_disk.img
  ```
  **Expected Hash:** `a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531`

### 4.2 Rufus Flashing Instructions
1. Launch [Rufus](https://rufus.ie/).
2. **Device:** Select the *disposable USB flash drive* (Verify that the capacity matches the USB stick and that the internal SSD is NOT selected).
3. **Boot selection:** Click **SELECT**, navigate to `\\wsl$\Ubuntu\home\ubuntu\myos\uefi_disk.img` (ensure file filter is set to *All files (\*.\*)*).
4. **Target system:** `UEFI (non CSM)`.
5. **Partition scheme:** `GPT`.
6. Click **START**. Confirm the warning that all existing data on the *selected USB drive* will be erased.
7. Wait for completion and safely remove or leave inserted for testing.

---

## 5. Stop Conditions & Failure Protocols

The operator must immediately halt testing if:
1. The USB drive model and capacity cannot be identified with 100% confidence.
2. The image checksum does not match `a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531`.
3. The flashing utility indicates that the target disk is a fixed internal NVMe storage unit.
4. Firmware setup screens offer to overwrite the Windows Boot Manager.
