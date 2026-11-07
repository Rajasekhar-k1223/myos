# ELSEA OS Sprint 5 Phase 7: PCI Controller Discovery & BAR5 Decoding

## 1. Discovery Criteria
The native PCI enumeration scanner discovers AHCI controllers by inspecting:
- **Base Class**: `0x01` (Mass Storage Controller)
- **Subclass**: `0x06` (Serial ATA)
- **Programming Interface (Prog-IF)**: `0x01` (AHCI 1.0)

## 2. BAR5 (ABAR) Decoding
- BAR5 contains the 32-bit or 64-bit base address of the AHCI memory-mapped register space.
- The base address register is validated to ensure non-zero base and 4 KiB/16 KiB page boundary alignment.
- The register window is mapped into virtual memory uncached via `vmm64_map_mmio(bar5_phys, 16384, VMM_MMIO_FLAG_UNCACHEABLE, &bar5_virt)`.
- Bus Mastering and Memory Space access are enabled in the PCI Command Register via `pci64_enable_bus_master()`.
