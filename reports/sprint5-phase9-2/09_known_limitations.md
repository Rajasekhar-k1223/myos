# ELSEA OS – Sprint 5 Phase 9.2: Report 09
# Known Architectural Nuances & Limitations

**Audit Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Arrow Lake-H / Core Ultra Series 2)  

---

## 1. Architectural Scope & Current Implementation Boundaries

This report outlines the known limitations, hardware nuances, and operational boundaries of ELSEA OS at the conclusion of Sprint 5.

---

## 2. Subsystem Limitations & Nuances

### 2.1 Internal Laptop Keyboard & Trackpad Routing (I2C/SPI)
- **Status:** **NOT IMPLEMENTED IN SPRINT 5**
- **Detail:** On modern Arrow Lake-H / Intel Core Ultra Series 2 laptops, built-in laptop keyboards and precision touchpads are routed through the **Intel Serial IO DesignWare I2C / SPI Controller** rather than legacy 8042 PS/2 or standard USB xHCI root hubs.
- **Limitation:** Built-in laptop keyboards and trackpads will not respond in ELSEA OS during Sprint 5.
- **Requirement:** The operator must connect an **external USB wired or wireless keyboard and mouse** to physical USB 3.0/3.2 Type-A or Type-C ports. Native USB HID over xHCI is 100% implemented and functional for external peripherals.

### 2.2 Secure Boot & Unsigned Development Binaries
- **Status:** **OPERATOR ACTION REQUIRED**
- **Detail:** `BOOTX64.EFI` is an unsigned development binary and does not carry a signature from Microsoft's third-party UEFI Certificate Authority.
- **Limitation:** Factory firmware with Secure Boot set to `Enabled` will reject the bootloader image with a security violation.
- **Requirement:** The operator must manually access BIOS Setup and set **Secure Boot** to `Disabled` (or enroll a development MOK) for physical testing.

### 2.3 Legacy SATA AHCI Controller Absence
- **Status:** **DETECTED PLATFORM CONDITION**
- **Detail:** Modern high-performance mobile architectures have eliminated SATA controllers in favor of pure PCIe NVMe M.2 interconnects.
- **Limitation:** PCI Class `0x010601` scans detect 0 AHCI controllers on the physical host machine.
- **Behavior:** The native AHCI driver is fully implemented and tested in QEMU; on the physical host, it logs an informational message and gracefully bypasses initialization without errors or panics.

### 2.4 Strict Read-Only Storage Policy (`BLOCK_ERR_READONLY`)
- **Status:** **INTENTIONAL DEFENSE-IN-DEPTH POLICY**
- **Detail:** To guarantee absolute protection for the computer's internal Windows NVMe drive and personal data, all block write operations unconditionally return `BLOCK_ERR_READONLY (-5)`.
- **Limitation:** Modifications made to settings or files within the graphical desktop will not persist across power cycles during this phase.

### 2.5 Development Sandbox Boundary (WSL2 / Linux)
- **Status:** **OPERATIONAL BOUNDARY**
- **Detail:** The automated agent operates inside a non-privileged WSL2 Linux container on Windows 11.
- **Limitation:** The container cannot directly execute hardware ACPI power-cycles, reflash physical USB flash drives, or modify UEFI NVRAM boot entries.
- **Requirement:** Physical bare-metal execution requires operator assistance using the provided runbook.
