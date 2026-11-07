# Known Limitations & Non-Implemented Features (Sprint 4 Phase 6)

## 1. Overview
In accordance with engineering integrity principles, this document clearly enumerates all architectural boundaries, known limitations, and features not implemented in ELSEA OS 2.0.0-rc1.

## 2. Documented Architecture Limitations

1. **Storage Controller Restrictions**:
   - The native x86-64 storage driver currently operates in **ATA PIO mode** (ports `0x1F0..0x1F7`).
   - Native **SATA AHCI DMA**, **NVMe PCIe**, and **USB Mass Storage** drivers are not implemented in the 64-bit kernel. Systems with AHCI-only or NVMe-only storage will require emulation or future driver enablement.
2. **Input Controller Dependency**:
   - Native x86-64 input relies on **PS/2 (i8042)** keyboard (IRQ1) and mouse (IRQ12).
   - Systems lacking physical PS/2 ports require "Legacy USB Support" in firmware to route USB HID devices through i8042 emulation.
3. **Graphics Output Mode Setting**:
   - Graphics rendering relies on UEFI Graphics Output Protocol (GOP) mode selection during boot. Dynamic runtime resolution switching via hardware registers without firmware reboot is not implemented.
   - Hardware GPU acceleration (Intel Iris, AMD Radeon, NVIDIA Nouveau) is not implemented; all compositing utilizes software blitting into the linear GOP framebuffer.
4. **Audio & Multimedia**:
   - No audio playback stack (ALSA/OSS clone, AC'97, HDA Intel) is implemented in the 64-bit kernel.
5. **Networking & Wireless**:
   - No Ethernet (RTL8139, Intel e1000) or Wi-Fi (802.11) network driver or TCP/IP stack is enabled in the 64-bit kernel.
6. **Symmetric Multiprocessing (SMP)**:
   - Kernel operates as a uniprocessor (BSP) system. AP cores remain halted via firmware.
7. **POSIX Compatibility**:
   - The userspace C library (`libelsea64`) provides a custom minimal freestanding subset (`sys_*` system calls, string utilities, memory functions). Full POSIX compliance (glibc, musl) is not supported.
8. **Physical Hardware Certification**:
   - **This release candidate is QEMU-CERTIFIED. PHYSICAL HARDWARE VALIDATION PENDING.**

