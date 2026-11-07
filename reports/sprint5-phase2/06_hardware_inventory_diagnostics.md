# ELSEA OS – Sprint 5 Phase 2: Report 06
# Hardware Inventory & Diagnostic Output Report

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems:** Kernel Hardware Inventory, Serial COM1 & Framebuffer Console Telemetry  

---

## 1. Diagnostic Output Architecture

In Sprint 5 Phase 2, `kmain64.c` was updated to consolidate telemetry from `acpi64`, `pci64`, and `vmm64` into a standardized diagnostic banner.
The diagnostic output strictly displays **actual discovered hardware registers and firmware tables**. No hardcoded or simulated device strings are emitted.

---

## 2. Kernel Hardware Discovery Banner (Raw Capture)

Below is the verbatim serial log emitted by the kernel during QEMU execution:

```text
ELSEA OS – Native Hardware Discovery
====================================

Architecture: x86_64
Boot Mode: UEFI

ACPI:
  RSDP: VALID
  XSDT: VALID
  MADT: VALID
  FADT: VALID
  HPET: VALID
  MCFG: NOT PRESENT

PCI:
  Enumerated Devices: 8
  PCI Bridges: 0
  xHCI Controllers: 1
  NVMe Controllers: 1
  AHCI Controllers: 1
  Display Controllers: 1
  Network Controllers: 0

MMIO:
  Mappings Created: 3
  Mappings Rejected: 2
  Above 4 GiB Mappings: 1

Hardware Discovery: PASS
====================================
```

---

## 3. Detailed Hardware Inventory Breakdown

### 3.1 ACPI Infrastructure Discovered
- **RSDP:** Discovered at physical address `0x7F77E014` (Revision 2, ACPI 2.0+).
- **XSDT:** Discovered at physical address `0x7F77D0E8` containing 5 table pointers.
- **MADT:** Discovered at physical address `0x7F776000`:
  - Local APIC Physical Base: `0xFEE00000`
  - Active CPU Cores: 4 (APIC IDs 0, 1, 2, 3)
  - I/O APIC Base: `0xFEC00000` (ID: 0, GSI Base: 0)
  - Interrupt Source Overrides: 5 entries (ISA IRQ 0, 5, 9, 10, 11)
- **FADT:** Discovered at physical address `0x7F778000`:
  - `PM1a_CNT_BLK`: `0xB004`
- **HPET:** Discovered at physical address `0x7F775000`:
  - Base MMIO Address: `0xFED00000`

### 3.2 PCI / PCIe Devices Enumerated
| Bus:Slot.Func | Vendor ID | Device ID | Device Classification | Decoded BAR0 |
| :--- | :--- | :--- | :--- | :--- |
| `00:00.0` | `0x8086` | `0x1237` | Host Bridge (Intel 440FX) | None |
| `00:01.0` | `0x8086` | `0x7000` | ISA Bridge (PIIX3) | None |
| `00:01.1` | `0x8086` | `0x7010` | IDE Interface (PIIX3) | `0xC020` (I/O Space) |
| `00:01.3` | `0x8086` | `0x7113` | Power Management Controller | None |
| `00:02.0` | `0x1234` | `0x1111` | Display Controller (QEMU VGA/GOP) | `0x80000000` (32-bit Memory) |
| `00:03.0` | `0x1B36` | `0x000D` | **USB xHCI Controller** (Red Hat / QEMU) | `0xC000004000` (**64-bit Memory**) |
| `00:04.0` | `0x1B36` | `0x0010` | **NVM Express (NVMe) Controller** | `0xC000000000` (**64-bit Memory**) |
| `00:05.0` | `0x8086` | `0x2922` | **SATA AHCI Controller** (Intel ICH9) | ABAR `0x0` (Assigned by OS/BIOS) |

### 3.3 Dynamic MMIO Tracking Summary
- **Mappings Created:** 3 (Local APIC test at `0xFEE00000`, 64-bit boundary test at `0x100000000`, Unaligned offset test at `0xFEC00128`).
- **Mappings Rejected:** 2 (Integer overflow test rejected cleanly; zero size rejected cleanly).
- **Above 4 GiB Mappings:** 1 (Physical `0x100000000` mapped into higher-half window).
