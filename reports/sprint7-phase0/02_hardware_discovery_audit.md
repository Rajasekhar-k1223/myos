# ELSEA OS – Sprint 7 Phase 0: Hardware Discovery Audit

## 1. Audit Scope & Discovery Mechanisms

The existing ELSEA OS x86-64 UEFI kernel employs multiple discovery vectors during early initialization:
- **CPUID**: Leaf-based processor feature enumeration.
- **UEFI Boot Services**: Memory map and GOP linear framebuffer passed via `boot_info_t`.
- **ACPI Tables**: Physical memory scanning from RSDP down through XSDT/RSDT.
- **PCI Configuration Space**: Port I/O (ports 0xCF8 / 0xCFC) and PCIe ECAM MMIO.

## 2. Granular Discovery Matrix

| Hardware Mechanism | Source Implementation | Status | Detailed Findings |
| :--- | :--- | :--- | :--- |
| **CPUID & Identification** | `src/arch/x86_64/cpu/cpuid64.c` | **IMPLEMENTED** | Queries vendor string ("GenuineIntel", "AuthenticAMD"), family, model, stepping, APIC, x2APIC, SSE, AVX, NX bit, RDRAND, and RDSEED. |
| **CPU Topology & APIC** | `src/arch/x86_64/interrupts/apic64.c` | **PARTIAL** | Reads `IA32_APIC_BASE` MSR (0x1B). Queries MADT entries; detects core count and BSP APIC ID. AP core initialization not implemented. |
| **UEFI Memory Map** | `src/arch/x86_64/memory/pmm64.c` | **IMPLEMENTED** | Parses EFI memory descriptors passed by bootloader. Classifies conventional RAM, ACPI reclaim, MMIO, and boot services memory. |
| **ACPI RSDP / XSDT / RSDT** | `src/arch/x86_64/drivers/acpi64.c` | **IMPLEMENTED** | Validates RSDP signature "RSD PTR ", ACPI 1.0 checksum (20 bytes), and ACPI 2.0+ extended checksum. Parses 64-bit XSDT or 32-bit RSDT pointers. |
| **MADT (APIC Table)** | `src/arch/x86_64/drivers/acpi64.c` | **IMPLEMENTED** | Parses Local APIC address, Local APIC entries (type 0), IOAPIC entries (type 1), ISO entries (type 2), and x2APIC entries (type 9). |
| **FADT (Fixed ACPI Desc)**| `src/arch/x86_64/drivers/acpi64.c` | **PARTIAL** | Parses PM1a/PM1b control block ports and ACPI 2.0+ `RESET_REG`. Does not parse DSDT pointer, PM timers, GPE blocks, or sleep registers. |
| **HPET Table** | `src/arch/x86_64/drivers/acpi64.c` | **PARTIAL** | Parses HPET base MMIO address and counter tick rate. Kernel driver does not enable HPET MMIO registers; uses APIC timer instead. |
| **MCFG (PCIe ECAM)** | `src/arch/x86_64/drivers/acpi64.c` | **IMPLEMENTED** | Parses PCIe ECAM segment base addresses and bus ranges (0..255). Supports multi-segment PCIe configuration spaces. |
| **PCI / PCIe Enumeration**| `src/arch/x86_64/drivers/pci64.c` | **IMPLEMENTED** | Scans buses 0..255, slots 0..31, functions 0..7 using PCIe ECAM with automatic fallback to Port I/O 0xCF8/0xCFC. Identifies class/subclass/prog-if. |
| **BAR & MMIO Mapping** | `src/arch/x86_64/drivers/pci64.c`, `vmm64.c` | **IMPLEMENTED** | Parses 32-bit and 64-bit BARs, determines size via all-ones mask, maps device MMIO pages dynamically via `vmm64_map_mmio()` with caching controls. |
| **DMA Allocation** | `src/arch/x86_64/memory/dma64.c` | **IMPLEMENTED** | Allocates physically contiguous pages below 4 GiB (`DMA_MAX_32BIT_ADDR`) with arbitrary power-of-two alignments (up to 64 KiB). |
| **Interrupt Routing** | `src/arch/x86_64/interrupts/ioapic64.c` | **IMPLEMENTED** | Maps IOAPIC MMIO, routes ISA IRQs (1, 12) to APIC vectors with polarity/trigger compliance from MADT Interrupt Source Overrides. |
| **USB xHCI & HID** | `src/arch/x86_64/drivers/usb/xhci64.c` | **IMPLEMENTED** | PCI discovery (class 0x0C, subclass 0x03, prog-if 0x30), operational registers, transfer rings, event ring, USB HID keyboard & mouse. |
| **NVMe Controller** | `src/arch/x86_64/drivers/nvme/nvme64.c` | **IMPLEMENTED** | PCI discovery (class 0x01, subclass 0x08, prog-if 0x02), Admin/IO submission and completion queues, PRP lists, namespace 1 read/write. |
| **AHCI SATA Controller** | `src/arch/x86_64/drivers/ahci/ahci64.c` | **IMPLEMENTED** | PCI discovery (class 0x01, subclass 0x06, prog-if 0x01), HBA MMIO, port command list, FIS receive, PRDT scatter-gather SATA transfer. |
| **Ethernet NIC** | `src/arch/x86_64/drivers/net/e1000_64.c` | **IMPLEMENTED** | PCI discovery (Intel 82540EM, 8086:100E), 64-descriptor circular DMA rings, link status tracking, full TCP/IP integration. |
| **GOP Framebuffer** | `src/arch/x86_64/drivers/gfx64.c` | **IMPLEMENTED** | UEFI linear framebuffer initialized by bootloader; software blitting with boundary validation. No GPU acceleration or modesetting. |
| **System Timers** | `src/arch/x86_64/interrupts/apic_timer64.c` | **IMPLEMENTED** | Local APIC timer in periodic mode (100 Hz), calibrated against 8254 PIT. Legacy 8259 PIC fully masked. |

## 3. Deficiencies and Missing Discovery Capabilities

1. **ACPI Device Tree (`_HID` / `_CID`)**: The kernel cannot discover non-PCI devices declared strictly within ACPI namespace (e.g., embedded controllers, I²C touchpads, GPIO pins, thermal zones).
2. **IOMMU / DMA Remapping (DMAR)**: The ACPI DMAR table (Intel VT-d) and IVRS table (AMD-Vi) are completely unparsed; bus master devices perform untranslated physical memory writes.
3. **Audio Controller Discovery**: While `pci64` detects PCI class 0x04 (Multimedia), the kernel registers no driver for Intel HD Audio or AC'97 in 64-bit mode.
