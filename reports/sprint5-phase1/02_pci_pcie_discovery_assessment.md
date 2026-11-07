# ELSEA OS – Sprint 5 Phase 1: Report 02
# PCI / PCIe Hardware Discovery Architecture Assessment

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Target Architecture:** x86-64 Native Kernel  
**Reference Target:** Intel Core Ultra 7 255H (Meteor Lake-H PCIe Root Complex)  

---

## 1. Objective & Scope

To design and specify the native 64-bit PCI and PCI Express (PCIe) enumeration subsystem for ELSEA OS. The design must provide comprehensive, non-destructive discovery of host controllers, endpoints, and bridges across modern x86-64 bare-metal platforms while maintaining zero risk to firmware or host hardware.

---

## 2. Legacy PCI Config Mechanism vs Modern PCIe ECAM

Modern x86-64 platforms provide two mechanisms to access PCI configuration space:

### 2.1 Mechanism #1: Legacy Port I/O (Ports 0xCF8 / 0xCFC)
- **Architecture:** 32-bit I/O ports `0xCF8` (CONFIG_ADDRESS) and `0xCFC` (CONFIG_DATA).
- **Addressing Limits:**
  - Bus 0..255 (8 bits)
  - Device/Slot 0..31 (5 bits)
  - Function 0..7 (3 bits)
  - Register Offset 0..255 (8 bits)
- **Status in ELSEA OS:** Implemented only in 32-bit kernel (`src/pci.c`). Absent in `kernel64.bin`.
- **Bare-Metal Assessment on Meteor Lake:**
  - Standard PCI Bus 0 devices (Host Bridge, Integrated GPU, Root xHCI, Integrated Storage) respond reliably to `0xCF8/0xCFC`.
  - However, extended PCIe registers (offsets `0x100..0xFFF`) containing PCIe Capabilities (AER, MSI-X, L1 PM Substates, LNKCAP) are **inaccessible** via Port I/O.
  - Devices on secondary buses behind Thunderbolt or chipset bridges may be hidden unless bridges are traversed or ECAM is used.

### 2.2 Mechanism #2: PCIe ECAM (Enhanced Configuration Access Mechanism)
- **Architecture:** Memory-Mapped I/O (MMIO) window where configuration space is mapped into the physical address space.
- **Addressing Capability:**
  - Direct 4096-byte configuration space per function (Offsets `0x000..0xFFF`).
  - Supports multiple PCI segments (Segment Groups).
- **Discovery:** Base physical address is provided by the ACPI **MCFG** (Memory Mapped Configuration Space Base Address Description Table).
- **Assessment:** Required for accessing PCIe advanced capabilities (MSI-X tables, NVMe extended capabilities, xHCI power management).

---

## 3. Native 64-Bit PCI Discovery Architecture (`pci64`)

The native 64-bit PCI subsystem will reside in `src/arch/x86_64/drivers/pci64.c` with the following design:

### 3.1 Device Identification Data Structure
```c
typedef struct {
    uint16_t segment;
    uint8_t  bus;
    uint8_t  slot;
    uint8_t  func;
    
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  class_code;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint8_t  revision;
    
    uint8_t  header_type;
    uint8_t  interrupt_line;
    uint8_t  interrupt_pin;
    
    /* Decoded Base Address Registers (BAR0..BAR5) */
    struct {
        uint64_t phys_base;
        uint64_t size_bytes;
        uint8_t  is_io;
        uint8_t  is_64bit;
        uint8_t  is_prefetchable;
    } bars[6];
} pci64_device_t;
```

### 3.2 Non-Destructive Safe BAR Probing Algorithm
Inspecting the size of a PCI BAR historically requires writing `0xFFFFFFFF` to the register and reading back the mask. If done improperly, this can corrupt live device memory decoding!
**The Safe Protocol:**
1. Read and save the active 32-bit BAR register value ($V_{orig}$).
2. Read Command Register (offset `0x04`) and temporarily disable Memory Space / IO Space decoding (`bits 0 and 1`).
3. Write `0xFFFFFFFF` to the BAR register.
4. Read the mask value ($M$).
5. Restore $V_{orig}$ immediately before re-enabling decoding.
6. Calculate size: $Size = \sim (M \ \& \ \sim 0xF) + 1$.
7. For 64-bit BARs (`(V_{orig} & 0x06) == 0x04`), repeat the sequence on BAR register $+ 1$ for the high 32 bits ($V_{high}$ and $M_{high}$).

### 3.3 Target Device Classification Reference
During enumeration, `pci64` classifies devices by Class / Subclass / Prog-IF:

| Target Subsystem | Class Code | Subclass | Prog-IF | Standard Controller Model on Target |
| :--- | :--- | :--- | :--- | :--- |
| **xHCI USB Host** | `0x0C` (Serial) | `0x03` (USB) | `0x30` (xHCI) | Intel Meteor Lake Integrated xHCI Controller |
| **NVMe Storage** | `0x01` (Mass Storage) | `0x08` (Non-Volatile) | `0x02` (NVM Express) | PCIe Gen 4x4 NVMe SSD (Samsung, Micron, WD) |
| **SATA / AHCI** | `0x01` (Mass Storage) | `0x06` (SATA) | `0x01` (AHCI 1.0) | Intel AHCI SATA Controller (if present) |
| **Display / GPU** | `0x03` (Display) | `0x00` (VGA) | `0x00` (VGA Compatible) | Intel Arc Graphics (Xe-LPG, Vendor `0x8086`) |
| **PCI Bridge** | `0x06` (Bridge) | `0x04` (PCI-to-PCI) | `0x00` (Standard) | Intel PCIe Root Port Bridges |

---

## 4. Implementation Phasing & Safety Guardrails

1. **Phase 1 (Discovery Only):** Implement read-only port I/O scanning (`0xCF8/0xCFC`) across Bus 0..255. Do not enable Bus Mastering or modify device control registers.
2. **Phase 2 (64-bit MMIO Mapping):** Implement dynamic MMIO page mapping in `vmm64` to map BARs above 4 GiB before accessing controller registers.
3. **Phase 3 (Bridge Recursion):** Recursively enumerate secondary and subordinate buses for multi-tier PCIe topologies.
