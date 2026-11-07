# ELSEA OS – Sprint 5 Phase 9.1: Report 12
# Known Architectural Nuances, Limitations & Operator Recommendations

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Arrow Lake-H / Meteor Lake Architecture)  

---

## 1. Executive Summary

This report documents the architectural nuances, hardware-specific behaviors, and operational considerations identified during Sprint 5 Phase 9 and Phase 9.1 for the Intel Core Ultra 7 255H target platform.

---

## 2. Identified Nuances & Solutions

### 2.1 Internal Laptop Keyboard & Trackpad Routing (Intel Serial IO I2C/SPI)
- **Nuance:** On modern Intel Core Ultra laptops, built-in laptop keyboards and precision touchpads are frequently connected via Intel Serial IO DesignWare I2C/SPI buses rather than the standard USB xHCI root hub.
- **Impact:** Built-in laptop keyboards and touchpads will not respond until native Intel Serial IO I2C/SPI drivers are implemented in future sprints.
- **Resolution:** The operator must connect an standard **external USB keyboard and external USB mouse** to physical USB 3.0/3.2 Type-A or Type-C ports. The native ELSEA OS xHCI driver immediately enumerates and binds to external USB input peripherals.

### 2.2 Secure Boot & Unsigned Development Binaries
- **Nuance:** Factory-configured Windows 11 systems have UEFI Secure Boot set to `Enabled`. Standard Microsoft UEFI Certificate Authority keys will reject unsigned operating system binaries such as `BOOTX64.EFI`.
- **Impact:** Booting the disposable USB drive without modifying Secure Boot will produce a firmware security error (e.g. `Security Boot Violation`).
- **Resolution:** The human operator must manually enter the UEFI BIOS Setup screen and set **Secure Boot** to `Disabled` (or enroll a custom development Machine Owner Key). Secure Boot can be re-enabled immediately after the test session.

### 2.3 Physical Absence of Legacy SATA AHCI Controllers
- **Nuance:** Modern mobile platforms (including Intel Core Ultra Series 2 / Arrow Lake-H) have physically eliminated legacy SATA controllers in favor of pure PCIe NVMe M.2 storage.
- **Impact:** The PCI bus scanner will discover 0 AHCI SATA controllers.
- **Resolution:** The native AHCI driver is designed with graceful degradation: when 0 AHCI controllers are found, it logs an informational notice and exits without error, allowing the storage manager to proceed exclusively with NVMe storage.

### 2.4 Virtualized Container Sandbox Boundary
- **Nuance:** The development environment executes within a Linux WSL2 container hosted on Microsoft Windows 11. The container does not possess raw ACPI shutdown/reboot privileges over the host hardware and cannot autonomously reflash physical USB drives or reboot into the UEFI BIOS.
- **Impact:** Bare-metal physical execution requires operator assistance (manual USB flashing and rebooting via Windows Advanced Startup or BIOS hotkeys).
- **Resolution:** The operator deployment runbook provides exact, non-destructive step-by-step instructions for the physical operator.

### 2.5 Strict Read-Only Storage Safety Gate
- **Nuance:** All block-device write operations are hardcoded to return `BLOCK_ERR_READONLY (-5)`.
- **Impact:** Desktop settings changes and file creations are not persisted across reboots during this phase.
- **Resolution:** This is an intentional defense-in-depth safety policy designed to guarantee 100% protection for the host computer's internal Windows drive.
