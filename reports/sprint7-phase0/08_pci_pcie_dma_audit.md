# ELSEA OS – Sprint 7 Phase 0: PCI/PCIe and DMA Subsystem Audit

## 1. PCI / PCIe Bus Subsystem Evaluation

ELSEA OS implements a dual-mode PCI discovery and configuration engine in `src/arch/x86_64/drivers/pci64.c`:

### Configuration Access Modes
1. **PCIe ECAM (Enhanced Configuration Access Mechanism)**:
   - Base physical address obtained dynamically from the ACPI `MCFG` table (`acpi64_get_pcie_ecam()`).
   - Supports 4096-byte extended configuration spaces.
   - Maps configuration pages into kernel virtual space using `vmm64_map_mmio()` as uncacheable device memory.
2. **Legacy PCI Mechanism #1 (Ports 0xCF8 / 0xCFC)**:
   - Serves as an automatic fallback when ACPI MCFG is absent or when accessing legacy PCI segments.
   - Limited to 256-byte configuration space and segment 0.

### PCI Enumeration Capabilities
- **Recursive Bus Scanning**: Enumerates 256 buses, 32 slots per bus, and 8 functions per slot.
- **Multi-Function Detection**: Checks bit 7 of the Header Type register (offset 0x0E) on function 0 before scanning subordinate functions.
- **Bridge Traversal**: Detects PCI-to-PCI bridges (Header Type 0x01) and records bridge topology in `pci64_inventory_t`.
- **Base Address Register (BAR) Processing**:
  - Distinguishes 32-bit Memory BARs, 64-bit Memory BARs, and Port I/O BARs.
  - Queries BAR allocation sizes by writing `0xFFFFFFFF` and reading back the mask.
  - Correctly advances index by 2 when handling 64-bit BAR pairs.

## 2. DMA Allocation Architecture & Memory Layout

DMA memory is managed by `src/arch/x86_64/memory/dma64.c`:

```
+---------------------------------------------------------------------------------+
| Physical Memory Address Space                                                   |
+---------------------------------------------------------------------------------+
| 0x00000000 - 0x00100000 (1 MB)    : Real-Mode BIOS / Trampoline Area            |
| 0x00100000 - 0x00200000 (2 MB)    : Low Memory Reserved                         |
| 0x00200000 - 0x01000000 (16 MB)   : Kernel Binary & Static BSS                  |
| 0x01000000 - 0xFFFFFFFF (4 GiB)   : 32-bit DMA Window (Identity Mapped)         |
|   |-- e1000 Circular Rings (128 KB)                                             |
|   |-- NVMe Admin & IO Queues (64 KB)                                            |
|   |-- AHCI Command List & PRDT (32 KB)                                          |
|   |-- USB xHCI DCBAA & Rings (256 KB)                                           |
| 0x100000000+ (> 4 GiB)            : High RAM / Extended Allocations             |
+---------------------------------------------------------------------------------+
```

### DMA Subsystem Features
- **Alignment Constraints**: Handles strict hardware alignment requirements (e.g. 64-byte alignment for xHCI transfer rings, 4 KiB page alignment for NVMe queue buffers, 64 KiB alignment for circular ring buffers).
- **Physical Boundary Enforcement**: Enforces `DMA_MAX_32BIT_ADDR` (0xFFFFFFFF) via `pmm64_alloc_frames_aligned()`, guaranteeing that legacy 32-bit PCI master devices (like Intel 82540EM) never receive physical addresses beyond their DMA addressing capability.
- **Statistics & Leak Tracking**: Maintains active buffer counts, active allocated bytes, allocation failure counters, and cumulative allocation/free counters.

## 3. Absence of IOMMU / DMA Remapping (DMAR)

A crucial architectural finding of this audit is the **complete absence of IOMMU / DMA remapping**:
- **Current Behavior**: Every PCI bus master device performs Direct Memory Access directly to raw physical host memory frames.
- **Security Implications**:
  - A compromised or malfunctioning PCI device (or hostile PCIe device attached via Thunderbolt / USB4) can execute unrestricted read/write DMA to any physical memory address, including kernel code, page directories, and secret cryptographic keys.
  - Device drivers must coordinate physical frame allocation manually rather than mapping scatter-gather virtual pages.
- **ACPI DMAR Status**: The kernel does not parse the ACPI `DMAR` table (Intel VT-d) or `IVRS` table (AMD-Vi).
- **Feasibility of IOMMU in Sprint 7**: High complexity (requires 4-level IOMMU page tables, context tables, root entry tables, fault recording registers, and invalidation queues). Gated for future security sprints.
