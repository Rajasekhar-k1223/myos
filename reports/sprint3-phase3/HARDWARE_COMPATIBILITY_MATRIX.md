# ELSEA OS – Hardware Compatibility Matrix
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **AUDITED & CLASSIFIED**

---

## 1. Executive Summary

This matrix establishes the definitive compatibility classification for ELSEA OS 1.0.4 across all major system components.

In accordance with Sprint 3 Phase 3 guidelines, a strict distinction is maintained between:
- **QEMU Validated:** Successfully tested and certified inside the virtualized QEMU environment.
- **Physically Tested:** Actually executed on physical hardware.
- **Physically Passed:** Executed on physical hardware with verified test evidence.
- **Physically Failed:** Executed on physical hardware and produced an unrecoverable failure.
- **Not Tested:** Feasible but omitted or unverified.
- **Unsupported by Hardware Architecture:** Incompatible due to fundamental architectural design (e.g., pure UEFI hardware attempting to run 16-bit real-mode BIOS code).
- **Blocked by Unavailable Hardware:** Testing cannot be executed because safe, compatible physical hardware is absent.

---

## 2. Master Hardware Compatibility Matrix

| Component / Subsystem | Architectural Requirement | QEMU Status | Physical Host Status | Overall Status Classification | Detailed Technical Assessment |
|---|---|---|---|---|---|
| **CPU Architecture** | 32-bit x86 Protected Mode | **Passed** | Supported (IA-32 mode) | **QEMU Validated / Hardware Untested** | Kernel uses 32-bit flat protected mode (`0x00000000`–`0xFFFFFFFF`). Modern Intel x86-64 CPUs support 32-bit compatibility mode. |
| **CPU Instruction Set** | **Intel i686 baseline (CMOV, FPU)** | **Passed** | Supported (IA-32 mode) | **QEMU Validated / Hardware Untested** | Disassembly proves `cmov` instructions are present throughout `elsea.bin`. Incompatible with 80386/486/586. Fully supported by modern CPUs. |
| **Physical Memory (RAM)** | Multiboot2 Memory Map (`type 6`) | **Passed** | Not Tested | **QEMU Validated / Hardware Untested** | PMM bitmap allocator parses physical memory up to 2 GiB in QEMU. |
| **Firmware Environment** | **Legacy BIOS / CSM** | **Passed** | **Absent (Class 3 UEFI)** | **Unsupported by Hardware Architecture** | Host Intel Core Ultra platform is pure UEFI Class 3. CSM was permanently eliminated by Intel; BIOS MBR bootstrap is impossible. |
| **Bootloader** | **GRUB 2 BIOS (`i386-pc`)** | **Passed** | **Incompatible** | **Unsupported by Hardware Architecture** | `elsea.iso` contains El Torito BIOS boot catalog (`eltorito.img`). Lacks EFI boot application (`BOOTX64.EFI`). |
| **Display Interface** | **VBE 3.0 Linear Framebuffer** | **Passed** | **Incompatible** | **Unsupported by Hardware Architecture** | Relies on GRUB real-mode VBE INT 10h to allocate linear framebuffer. UEFI GOP is not implemented in current 32-bit boot path. |
| **Desktop Compositor** | **LVGL v8 (Software Rasterizer)** | **Passed** | Not Tested | **QEMU Validated / Hardware Untested** | 1024x768x32bpp double-buffered rendering works flawlessly in virtual LFB. |
| **Storage Controller** | **ATA PIO (ISA Ports 0x1F0–0x1F7)** | **Passed** | **Absent (No IDE Ports)** | **Unsupported by Hardware Architecture** | Modern chipsets route storage through AHCI/NVMe/VMD. Port `0x1F0` does not exist on modern physical motherboards. |
| **Partition Table** | **MBR (Master Boot Record)** | **Passed** | Incompatible with UEFI | **QEMU Validated / Hardware Untested** | MBR partition table with start LBA 2048, type `0x83`. Pure UEFI systems mandate GPT for boot disks. |
| **Filesystem** | **Native EXT2 (Read/Write)** | **Passed** | Not Tested | **QEMU Validated / Hardware Untested** | Superblock `0xEF53`, 1024-byte block size, inode allocation certified in virtual testing (`e2fsck` exit code 0). |
| **Persistent Root** | **Transition initrd (/) -> EXT2 (/)** | **Passed** | Blocked | **Blocked by Unavailable Hardware** | Full transition to persistent EXT2 root verified in QEMU. Physical testing blocked by absence of authorized secondary drive. |
| **Keyboard Input** | **Intel 8042 PS/2 Controller (IRQ 1)** | **Passed** | **Absent (No 8042)** | **Unsupported by Hardware Architecture** | Port `0x60/0x64` polling/interrupts. Modern hardware uses USB xHCI / I2C HID keyboards with no legacy emulation. |
| **Mouse Input** | **PS/2 Aux Port (IntelliMouse IRQ 12)**| **Passed** | **Absent (No 8042 Aux)**| **Unsupported by Hardware Architecture** | Auxiliary mouse packets on IRQ 12. Modern hardware uses USB/I2C precision touchpads. |
| **Cold Reboot Cycle** | **State Persistence across Reboots** | **Passed** | Blocked | **Blocked by Unavailable Hardware** | 3 consecutive cold reboots verified clean in QEMU. Physical test blocked. |
| **Failure Recovery** | **Fallback to `/initrd` on error** | **Passed** | Blocked | **Blocked by Unavailable Hardware** | 4 failure injection tests certified in QEMU. Physical test blocked. |

---

## 3. Physical Hardware Compatibility Breakdown

### 3.1 What Works Today (QEMU & Legacy x86 Hardware)
- An older physical PC manufactured between **1998 and 2018** featuring:
  - Intel Pentium Pro through 7th/8th Gen Core, or AMD equivalent.
  - Legacy BIOS or UEFI with **CSM enabled**.
  - Legacy IDE storage controller or SATA controller set to **IDE Compatibility Mode** in BIOS setup.
  - Physical PS/2 keyboard/mouse ports or robust BIOS USB Legacy Keyboard/Mouse Emulation.
  - VESA BIOS Extensions (VBE) 2.0/3.0 video BIOS.

### 3.2 What Fails on Modern Bare Metal (2020+ Platforms)
- Any contemporary computer (such as Intel 10th–14th Gen, Intel Core Ultra Meteor Lake, AMD Zen 3/4 laptops) will encounter:
  1. **Firmware failure:** The ISO cannot boot because the system lacks CSM and the ISO lacks `BOOTX64.EFI`.
  2. **Storage failure:** If booted through a custom chainloader, the ATA driver cannot detect the NVMe SSD or AHCI SATA drive.
  3. **Input failure:** The keyboard and mouse will not respond because there is no 8042 PS/2 controller.
  4. **Display failure:** The linear framebuffer cannot be negotiated without UEFI GOP.

---

## 4. Certification Verdict

In strict conformance with Sprint 3 Phase 3 Section 12:
- **No physical hardware certification is claimed based on virtual tests.**
- **Physical testing on the current development machine is formally designated:**  
  **BLOCKED – PHYSICAL HARDWARE NOT AVAILABLE**
