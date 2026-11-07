# ELSEA OS – Sprint 5 Phase 9: Report 05
# PCI/PCIe & ACPI Hardware Discovery Infrastructure

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems Covered:** ACPI 2.0+ Root Tables, PCIe ECAM / Legacy CF8/CFC, Dynamic MMIO  

---

## 1. Executive Summary

This report assesses the native 64-bit hardware discovery layer in ELSEA OS:
1. **ACPI Table Discovery:** Parsing RSDP (Revision 2), XSDT, MADT, FADT, HPET, and MCFG.
2. **PCI/PCIe Device Enumeration:** Scanning PCI buses 0..255 using ports `0xCF8`/`0xCFC` with fallback to PCIe ECAM MMIO.
3. **Dynamic MMIO Mapper:** Safe on-demand virtual memory mapping for device BARs both below and above the 4 GiB physical boundary.

---

## 2. ACPI 2.0+ Architecture & Table Parsing (`acpi64.c`)

### 2.1 Root System Description Pointer (RSDP)
- **Handoff:** Passed by `BOOTX64.EFI` in `boot_info_t.rsdp_addr`.
- **Validation:** Confirms signature `"RSD PTR "` and validates both the first 20 bytes (ACPI 1.0 checksum) and full 36 bytes (ACPI 2.0+ extended checksum).
- **Root Table Selection:** Prefers 64-bit `XSDT` address over 32-bit `RSDT`.

### 2.2 Discovered ACPI Tables
- **XSDT (Extended System Description Table):** Enumerate 64-bit physical pointers to system description tables.
- **FADT (Fixed ACPI Description Table):** Locates Power Management 1a/1b registers (`PM1a_CNT_BLK`), reset registers, and sleep control.
- **MADT (Multiple APIC Description Table):** Locates LAPIC physical base, IOAPIC addresses, and Interrupt Source Overrides.
- **HPET (High Precision Event Timer):** Discovers base MMIO address (`0xFED00000`) and counter capabilities.
- **MCFG (Memory Mapped Configuration Table):** Locates PCIe Enhanced Configuration Access Mechanism (ECAM) base address ranges.

---

## 3. Dynamic MMIO Virtual Memory Mapper (`mmio64.c`)

To safely interact with memory-mapped device registers without hardcoding virtual addresses or risking kernel corruption:
1. **Reserved Virtual Pool:** Allocates pages within `0xFFFFFF8000000000` to `0xFFFFFFFFFFFFFFFF`.
2. **Page Attributes:** Mapped with `PAGE_PRESENT | PAGE_WRITABLE | PAGE_PWT | PAGE_PCD` (Cache-Disable & Write-Through).
3. **Boundary Verification:**
   - Supports 32-bit MMIO ($< 4\text{ GiB}$, e.g. Local APIC `0xFEE00000`, HPET `0xFED00000`).
   - Supports 64-bit MMIO ($> 4\text{ GiB}$, e.g. PCIe NVMe BAR0 at `0xC000000000`).
   - Correctly preserves intra-page byte offsets (`phys_addr & 0xFFF`).
   - Rejects zero-size allocation requests and arithmetic integer overflow addresses (`0xFFFFFFFFFFFFF000`).
   - Controlled unmapping via `mmio64_unmap()` clears page table entries and flushes TLB via `invlpg`.

---

## 4. PCI Bus Enumeration & Non-Destructive BAR Decoding (`pci64.c`)

### 4.1 Bus Enumerator
- Scans all 256 buses, 32 devices per bus, and 8 functions per device.
- Safely identifies non-existent devices (`Vendor ID == 0xFFFF`) without faulting.
- Accurately identifies PCI bridge devices (`Header Type == 0x01`) and standard peripherals (`Header Type == 0x00`).

### 4.2 Non-Destructive BAR Decoding
- Reads BAR register values directly without issuing size-probing writes (`0xFFFFFFFF`) during regular boot scan.
- Correctly decodes:
  - 32-bit Memory BARs.
  - 64-bit Memory BARs (aggregates low 32 bits from BAR[n] and high 32 bits from BAR[n+1]).
  - I/O Space BARs (identifies port base addresses).

---

## 5. Verification Test Suite Results

| Test ID | Subsystem | Description | Result |
| :--- | :--- | :--- | :--- |
| `ACPI-01` | ACPI | RSDP Revision 2 & Extended Checksum Verification | **PASS** |
| `ACPI-02` | ACPI | XSDT 64-bit Pointer Traversal | **PASS** |
| `ACPI-03` | ACPI | MADT Parsing (Cores, IOAPICs, ISOs) | **PASS** |
| `ACPI-04` | ACPI | MCFG PCIe ECAM Segment Parsing | **PASS** |
| `ACPI-05` | ACPI | Corrupt Table Checksum Rejection | **PASS** |
| `MMIO-01` | MMIO | Physical Mapping Below 4 GiB | **PASS** |
| `MMIO-02` | MMIO | Physical Mapping Above 4 GiB | **PASS** |
| `MMIO-03` | MMIO | Page Offset Preservation | **PASS** |
| `MMIO-04` | MMIO | Arithmetic Overflow Rejection | **PASS** |
| `MMIO-05` | MMIO | Controlled Virtual Unmapping | **PASS** |
| `PCI-01` | PCI | Bus Enumeration (8 devices discovered) | **PASS** |
| `PCI-02` | PCI | Host Bridge Discovery (Vendor 0x8086, Device 0x1237) | **PASS** |
| `PCI-03` | PCI | Non-Existent Device Handling (0xFFFFFFFF) | **PASS** |
| `PCI-04` | PCI | Non-Destructive 64-bit BAR Decoding | **PASS** |
