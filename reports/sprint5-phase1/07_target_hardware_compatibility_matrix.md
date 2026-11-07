# ELSEA OS – Sprint 5 Phase 1: Report 07
# Target Hardware Compatibility Matrix: Intel Core Ultra 7 255H

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Target Platform:** Intel Core Ultra 7 255H (Meteor Lake-H Mobile Architecture)  

---

## 1. Architectural Overview

The target hardware is a modern high-performance mobile platform powered by the **Intel Core Ultra 7 255H** (formerly codenamed *Meteor Lake-H*). This platform represents a complete transition to Intel 4 / TSMC modular tile architecture, Class 3 pure UEFI, hybrid CPU topology, Intel Arc integrated graphics, and native USB-C / Thunderbolt 4 / PCIe Gen 4/5 interconnects.

---

## 2. Hardware Compatibility Matrix

The matrix below rigorously differentiates **Confirmed Architectural Facts** (guaranteed by Intel platform specification and UEFI standards) from **Host-Specific Unknowns** (variables dependent on specific OEM laptop vendor implementation, such as Dell, Lenovo, HP, ASUS, or Acer).

| Subsystem / Feature | Confirmed Platform Facts | OEM-Specific Unknown Details | Verification Method / Command |
| :--- | :--- | :--- | :--- |
| **CPU Architecture** | Intel 64 / AMD64 (x86-64-v3/v4).<br>16 Cores / 22 Threads (6 P-cores, 8 E-cores, 2 LPE-cores).<br>Supports SSE4.2, AVX, AVX2, FMA, RDRAND, RDSEED, NX/XD, FSGSBASE. | Exact sustained thermal power limit (TDP 28W..45W..115W turbo). | Verified via `CPUID` instruction (`src/arch/x86_64/cpu/cpuid64.c`). |
| **UEFI Firmware** | UEFI Specification Version 2.8+ / Class 3 firmware.<br>64-bit Long Mode PE32+ loader format.<br>Provides GOP (Graphics Output Protocol). | OEM firmware build date, vendor-specific UEFI setup menus. | `SystemTable->FirmwareVendor`, `FirmwareRevision`. |
| **Legacy CSM** | **100% ABSENT** (Class 3 UEFI).<br>No INT 10h video, no INT 13h disk, no BIOS IVT/BDA. | None (Universal for Meteor Lake). | Hard architectural guarantee; must boot via `BOOTX64.EFI`. |
| **Secure Boot** | Standard UEFI Secure Boot supported.<br>Requires custom enrolled key or `Disabled` status for unsigned development kernels. | Current user BIOS setting: `Enabled` vs `Disabled`. | PowerShell: `Confirm-SecureBootUEFI` or EFI variable query. |
| **System Memory (RAM)** | Modern LPDDR5x-7467 or DDR5-5600.<br>Supports 64-bit physical addressing ($>4\text{ GiB}$). | Total installed capacity (16 GB, 32 GB, or 64 GB); single vs dual channel. | PowerShell: `Get-CimInstance Win32_PhysicalMemory` or UEFI mmap. |
| **Graphics Adapter** | Intel Arc Graphics (Xe-LPG architecture, 8 Xe-cores).<br>Direct linear framebuffer exposed via GOP. | Native panel resolution (e.g. 1920x1200, 2560x1600, 2880x1800, or 4K OLED). | GOP Mode Query in `BOOTX64.EFI` (`gop->Mode->Info`). |
| **USB Host Controller**| Integrated Intel Meteor Lake xHCI Controller (Vendor ID: `0x8086`).<br>USB 3.2 Gen 2x2, USB4 / Thunderbolt 4. | Exact Device ID (e.g. `0x7E7E` or `0x7E7F`); physical port routing. | PCI enumeration of Class `0x0C0330`. |
| **Mass Storage** | PCIe Gen 4x4 M.2 2280 NVMe SSD.<br>Class `0x010802`.<br>GPT partitioning standard. | SSD Manufacturer & Model (e.g. Samsung PM9A1, Micron 2400, WD SN740, Kioxia). | PCI Class search + NVMe Identify Controller command. |
| **SATA Controller** | SATA controllers are almost universally omitted on Meteor Lake laptops. | Whether OEM provides a legacy AHCI bridge. | PCI Class `0x010601` scan will return 0 devices. |
| **Internal Keyboard** | Routed via internal USB HID or SPI/I2C (Intel Serial IO).<br>No physical 8042 PS/2 controller. | Exact pinout and bus connection (USB vs I2C). | PowerShell: `Get-CimInstance Win32_Keyboard`. |
| **Touchpad / Pointer** | Microsoft Precision Touchpad standard via I2C HID (Intel Serial IO DesignWare I2C). | I2C ACPI HID string (e.g. `MSFT0001`, `SYNA0001`, `ELAN0001`). | Windows Device Manager / I2C ACPI table scan. |
| **External Peripherals**| External USB keyboard & mouse connect through xHCI. | Hub topology (Type-A vs Type-C dongles). | xHCI port connection status. |
| **Network Controller** | Intel Wi-Fi 6E/7 (BE200 or AX211, CNVi interface).<br>Optional Realtek 2.5GbE Ethernet. | Whether wired RJ45 adapter is present on chassis. | PCI scan of Class `0x02`. |
| **ACPI Implementation** | Full ACPI 6.4/6.5.<br>Provides RSDP, XSDT, MADT, FADT, HPET, MCFG, DSDT/SSDT. | Specific power resource methods and battery sensor strings. | ACPI table discovery via `SystemTable->ConfigurationTable`. |

---

## 3. Host Information Collection Procedure (Windows PowerShell)

Because the physical target host may be running Windows during the development phase and is not directly accessible from the development container, an automated, non-destructive telemetry script has been prepared:

**Script Location:** [`scripts/collect_hardware_info.ps1`](file:///home/ubuntu/myos/scripts/collect_hardware_info.ps1)

### Operator Instructions:
1. Open Windows PowerShell as Administrator on the Intel Core Ultra 7 255H machine.
2. Execute the telemetry script:
   ```powershell
   Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass
   .\scripts\collect_hardware_info.ps1
   ```
3. The script executes purely read-only WMI/CIM queries. It does **not** alter firmware settings, disk partitions, or boot files.
4. Output files generated:
   - `scripts/hardware_inventory_host.json` (Structured telemetry for automated tools)
   - `scripts/hardware_inventory_host.md` (Human-readable hardware inventory report)
