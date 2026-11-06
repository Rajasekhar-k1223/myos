# ELSEA OS – Known Hardware & Architectural Limitations
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **TECHNICAL AUDIT & RISK REGISTER**

---

## 1. Executive Summary

This document serves as the formal architectural risk register and limitation catalog for ELSEA OS 1.0.4 following the Sprint 3 Phase 3 Hardware Validation Audit. It identifies the hardware boundaries, design constraints, and subsystem gaps that currently restrict ELSEA OS from executing on contemporary x86 bare-metal systems.

---

## 2. Limitation Catalog

### 2.1 Firmware & Boot Subsystem Limitations
1. **UEFI Class 3 Incompatibility:**
   - **Limitation:** ELSEA OS cannot boot on computers manufactured after 2020 that lack a Compatibility Support Module (CSM).
   - **Technical Root Cause:** Bootloader is GRUB 2 `i386-pc` targeting 16-bit real mode / 32-bit protected mode BIOS MBR. Class 3 UEFI platforms firmware firmware does not execute MBR bootstrap code or load real-mode option ROMs.
   - **Resolution Roadmap:** Develop a 64-bit UEFI boot application (`BOOTX64.EFI`) conforming to the Multiboot2 or Linux EFI Handover specification (Sprint 4).

2. **Absence of Secure Boot Signing:**
   - **Limitation:** Even on UEFI systems where CSM or UEFI booting is possible, Secure Boot rejects the ELSEA OS binaries.
   - **Technical Root Cause:** The kernel and bootloader lack Microsoft 3rd Party UEFI CA digital signatures.
   - **Resolution Roadmap:** Users must disable Secure Boot in UEFI firmware setup, or a signed shim loader must be provisioned.

3. **MBR Partitioning Limit:**
   - **Limitation:** ELSEA OS installer configures Master Boot Record (MBR) partition tables.
   - **Technical Root Cause:** MBR 32-bit LBA sector counts cap maximum addressable disk size at 2.2 TB (with 512-byte sectors). Modern bare-metal UEFI specifications mandate GPT (GUID Partition Table) for boot disks.
   - **Resolution Roadmap:** Implement native GPT header and partition array parser/writer.

---

### 2.2 Storage Subsystem Limitations
4. **Reliance on Legacy ATA PIO Ports (0x1F0):**
   - **Limitation:** The persistent root filesystem cannot be accessed on modern bare-metal systems.
   - **Technical Root Cause:** The active storage driver communicates via ISA I/O ports `0x1F0`–`0x1F7`. Modern Intel/AMD platforms do not decode legacy IDE I/O ports; SATA is routed through AHCI and PCIe through NVMe.
   - **Resolution Roadmap:** Upgrade `src/storage/storage_ahci.c` and `storage_nvme.c` from prototype stubs to fully active boot-critical drivers.

5. **Lack of Bus Master DMA:**
   - **Limitation:** Disk transfers consume 100% of CPU cycles, stalling user input and causing audio/video stutter during file copies.
   - **Technical Root Cause:** Driver transfers all 512-byte sectors word-by-word using CPU `inw`/`outw` spinloops without PCI PRDT DMA channels.
   - **Resolution Roadmap:** Implement Bus Master DMA controller support for IDE/SATA.

6. **EXT2 Non-Journaled Filesystem:**
   - **Limitation:** An abrupt power interruption or dirty unmount leaves filesystem structures in an inconsistent state, requiring an offline `fsck`.
   - **Technical Root Cause:** EXT2 does not maintain a circular transaction journal (`jbd2` equivalent).
   - **Resolution Roadmap:** Maintain clean sync/flush operations on shutdown; evaluate EXT4 read/write journal support in future phases.

---

### 2.3 Display & Graphics Limitations
7. **VBE BIOS Real-Mode Dependence:**
   - **Limitation:** Display output cannot be initialized on native UEFI platforms.
   - **Technical Root Cause:** The linear framebuffer is set up by GRUB via VBE INT 10h real-mode BIOS interrupts. Pure UEFI platforms do not support INT 10h.
   - **Resolution Roadmap:** Implement UEFI GOP (Graphics Output Protocol) framebuffer acquisition in the UEFI bootloader.

8. **Lack of Hardware 2D/3D GPU Acceleration:**
   - **Limitation:** Window drawing, UI compositing, and widget rendering rely entirely on CPU software rasterization.
   - **Technical Root Cause:** No hardware GPU drivers (Intel Iris/Arc, AMD Radeon, NVIDIA) exist; LVGL blits pixel buffers directly into system RAM. High-resolution screens (4K/QHD) will suffer severe frame drops.
   - **Resolution Roadmap:** Framebuffer caching, dirty-rectangle optimization, and MTRR/PAT Write-Combining configuration.

---

### 2.4 Human Interface & Peripheral Limitations
9. **Extinction of 8042 PS/2 Hardware:**
   - **Limitation:** Keyboards and mice will not function on modern laptops or motherboards.
   - **Technical Root Cause:** Driver listens on I/O ports `0x60`/`0x64` (IRQ 1 / IRQ 12). Modern motherboards do not have 8042 microcontrollers and use USB xHCI / I2C HID buses exclusively.
   - **Resolution Roadmap:** Implement a native USB 2.0/3.0 stack with xHCI controller driver and USB HID boot protocol support.

10. **Serial Port Debugging Absence on Consumer Hardware:**
    - **Limitation:** COM1 serial debugging (`0x3F8`) cannot be captured on modern laptops.
    - **Technical Root Cause:** Modern consumer motherboards do not expose RS-232 DB9 serial ports. Debugging requires an on-screen graphical kernel panic log or USB debug cable.

---

### 2.5 CPU Instruction Set Limitations
11. **i686 Minimum Instruction Requirement:**
    - **Limitation:** ELSEA OS cannot run on 80386, 80486, or early Pentium (586) systems.
    - **Technical Root Cause:** The kernel binary contains conditional move (`cmov`) instructions emitted by GCC, which trigger Invalid Opcode (`#UD`) exceptions on pre-Pentium Pro processors.
    - **Resolution Roadmap:** Document the i686 baseline as an intentional system requirement, or compile with `-march=i386` if legacy retro-PC support is desired.

---

## 3. Physical Safety & Testing Constraint

12. **Development Environment Boundary:**
    - **Limitation:** Destructive physical bare-metal testing cannot be performed on the primary host machine.
    - **Technical Root Cause:** The host machine houses the user's primary Windows 11 installation and WSL development containers. Modifying host partition tables or issuing raw storage writes violates mandatory safety rules and causes permanent user data loss.
    - **Resolution Roadmap:** Physical bare-metal validation requires an isolated secondary test PC or dedicated disposable external USB/SATA media with explicit confirmation.
