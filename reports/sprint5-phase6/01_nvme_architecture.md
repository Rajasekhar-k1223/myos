# ELSEA OS Sprint 5 Phase 6: PCIe NVMe Architecture

## 1. Overview
Sprint 5 Phase 6 introduces native PCIe NVM Express (NVMe) 1.3/1.4 storage controller discovery, initialization, and read-only block I/O operations to the ELSEA OS x86-64 long-mode kernel.

## 2. Hardware Discovery & BAR0 Decoding
- **PCI Class**: `0x01` (Mass Storage Controller)
- **PCI Subclass**: `0x08` (Non-Volatile Memory)
- **Programming Interface (Prog-IF)**: `0x02` (NVM Express)
- **BAR0 Register Window**: 64-bit Memory Space Register Window, dynamically mapped via `vmm64_map_mmio()` as uncacheable (`VMM_MMIO_FLAG_UNCACHEABLE`).
- **Bus Mastering**: Enabled via `pci64_enable_bus_master()`, activating PCI Command Register bits 1 (Memory Space) and 2 (Bus Master).

## 3. Register Layout
All NVMe controller registers are accessed through offsets from the base virtual address returned by `vmm64_map_mmio()`:
- `0x00` (8 bytes): `CAP` (Controller Capabilities)
- `0x08` (4 bytes): `VS` (Version)
- `0x0C` (4 bytes): `INTMS` (Interrupt Mask Set)
- `0x10` (4 bytes): `INTMC` (Interrupt Mask Clear)
- `0x14` (4 bytes): `CC` (Controller Configuration)
- `0x1C` (4 bytes): `CSTS` (Controller Status)
- `0x20` (4 bytes): `NSSR` (NVM Subsystem Reset)
- `0x24` (4 bytes): `AQA` (Admin Queue Attributes)
- `0x28` (8 bytes): `ASQ` (Admin Submission Queue Base Address)
- `0x30` (8 bytes): `ACQ` (Admin Completion Queue Base Address)
- `0x1000`: Base address of the Doorbell Register Array.
