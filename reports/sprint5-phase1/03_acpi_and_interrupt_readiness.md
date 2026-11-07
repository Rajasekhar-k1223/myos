# ELSEA OS – Sprint 5 Phase 1: Report 03
# ACPI & Interrupt Routing Readiness Assessment

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems:** Advanced Configuration and Power Interface (ACPI 2.0+), Local APIC, IOAPIC, MSI/MSI-X  
**Target Platform:** Intel Core Ultra 7 255H (Meteor Lake Hybrid CPU Architecture)  

---

## 1. Executive Assessment

Modern x86-64 bare-metal platforms, including the Intel Core Ultra 7 255H target, require ACPI for hardware topology discovery and interrupt routing. The legacy 8259 PIC and BIOS memory tables do not exist on UEFI Class 3 systems. Currently, ELSEA OS has:
- **ACPI:** 0% in 64-bit mode (32-bit `src/acpi.c` uses BIOS scanning only).
- **Interrupts:** 64-bit IDT is functional, but IRQ routing relies strictly on legacy 8259 PIC and PIT (`pit64.c`).
- **APIC / IOAPIC:** Missing in 64-bit mode (32-bit `src/apic.c` has basic Local APIC, no IOAPIC).

---

## 2. ACPI Table Acquisition & Validation Pipeline

### 2.1 Bootloader Handoff (RSDP Discovery)
On UEFI bare metal, RSDP cannot be found by scanning `0xE0000..0xFFFFF`. It must be captured by `BOOTX64.EFI` prior to `ExitBootServices`:
1. Scan `SystemTable->ConfigurationTable[i]`.
2. Compare `VendorGuid` against `ACPI_20_TABLE_GUID`:
   `{0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81}}`
3. Fallback to `ACPI_10_TABLE_GUID`:
   `{0xeb9d2d30, 0x2d88, 0x11d3, {0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}}`
4. Assign `VendorTable` physical address to `g_boot_info.acpi_rsdp`.

### 2.2 RSDP Structure & Checksum Verification
```c
struct rsdp_v2_descriptor {
    char     signature[8];    /* "RSD PTR " */
    uint8_t  checksum;        /* Byte sum of first 20 bytes == 0 */
    char     oemid[6];
    uint8_t  revision;        /* 0 for ACPI 1.0, 2 for ACPI 2.0+ */
    uint32_t rsdt_address;    /* 32-bit physical address */
    uint32_t length;          /* Total structure length (36 bytes for v2) */
    uint64_t xsdt_address;    /* 64-bit physical address of XSDT */
    uint8_t  extended_checksum;/* Byte sum of entire 36 bytes == 0 */
    uint8_t  reserved[3];
} __attribute__((packed));
```

### 2.3 XSDT Parsing Algorithm
- If `revision >= 2` and `xsdt_address != 0`:
  - Map `xsdt_address` into VMM memory.
  - Verify signature equals `"XSDT"`.
  - Calculate entry count: $N = (Length - sizeof(sdt\_header)) / 8$.
  - Iterate through 64-bit pointers `uint64_t* entries = (uint64_t*)(xsdt + 1)`.
- If `revision == 0` or XSDT invalid:
  - Fallback to 32-bit `rsdt_address` (4-byte pointers).

---

## 3. Essential ACPI Tables for Meteor Lake

### 3.1 MADT (Multiple APIC Description Table - Signature `"APIC"`)
The MADT provides the hardware layout for symmetric multiprocessing (SMP) and interrupt controllers:
- **Local APIC Base Address:** Physical MMIO base of LAPIC (typically `0xFEE00000`).
- **Type 0 (Processor Local APIC):** APIC ID, ACPI Processor UID, Flags (Bit 0 = Enabled).
- **Type 1 (I/O APIC):** I/O APIC ID, Physical MMIO Base (typically `0xFEC00000`), Global System Interrupt (GSI) Base.
- **Type 2 (Interrupt Source Override):** Maps legacy ISA IRQs (e.g. IRQ0 PIT or IRQ1 Keyboard) to modern GSIs, noting active-high/low and edge/level trigger polarity.
- **Type 9 (Processor Local x2APIC):** 32-bit x2APIC ID for CPUs with high core/thread counts.

### 3.2 FADT (Fixed ACPI Description Table - Signature `"FACP"`)
- **Power Management Ports:** `PM1a_CNT_BLK`, `PM1b_CNT_BLK`, `SMI_CMD`.
- **System Reset:** `RESET_REG` (Generic Address Structure) and `RESET_VALUE` allowing clean hardware reboot via ACPI write without keyboard controller strobing.

### 3.3 HPET (High Precision Event Timer Table - Signature `"HPET"`)
- Provides base physical address of the HPET MMIO register block (typically `0xFED00000`), critical for establishing high-resolution timing on platforms where PIT is unreliable.

### 3.4 MCFG (PCI Express Memory Mapped Configuration Table - Signature `"MCFG"`)
- Specifies physical base address of PCIe ECAM space and covered bus ranges (e.g. Bus 0..255).

---

## 4. Interrupt Architecture Evolution Roadmap

```mermaid
flowchart TD
    subgraph Current_State [Current Sprint 4 Implementation]
        PIT[8259 PIT / PIC] -->|IRQ 0-15| IDT[IDT64 Vectors 32-47]
        PS2[i8042 Keyboard / Mouse] -->|IRQ 1, 12| IDT
    end

    subgraph Phase2_Target [Sprint 5 Phase 2 Target Architecture]
        ACPI_MADT[ACPI MADT Parser] --> LAPIC[Local APIC Driver]
        ACPI_MADT --> IOAPIC[I/O APIC Driver]
        LAPIC -->|Timer Vector 0x40| IDT64[Native 64-bit IDT]
        IOAPIC -->|PCI GSI Vectors| IDT64
        PCIe_MSI[MSI / MSI-X Controller] -->|Direct Message Vectors| IDT64
    end

    Current_State -.->|Modernization Migration| Phase2_Target
```

### 4.1 Comparison Table

| Attribute | Legacy PIC / PIT (Current) | Local APIC + IOAPIC + MSI (Target) |
| :--- | :--- | :--- |
| **Max Interrupt Vectors** | 15 shared lines | 224 user-defined vectors |
| **PCIe Device Compatibility** | Incompatible on modern mobile chipsets | Native support via MSI / MSI-X |
| **Timer Precision** | 1.193 MHz base, microsecond jitter | Nanosecond precision (APIC Timer / TSC / HPET) |
| **Multi-Core Interrupt Routing** | BSP only (Uniprocessor) | Dynamically routed to any logical core (SMP) |
| **Bare-Metal Meteor Lake Support**| **FAILS** | **MANDATORY** |
