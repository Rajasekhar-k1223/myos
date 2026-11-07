# ELSEA OS Sprint 5 Phase 7: DMA Command Structures & PRDT Architecture

## 1. Per-Port Memory Layout
All DMA structures for an active port reside within a single 4096-byte contiguous physical page allocated via `dma64_alloc()`:
- **Command List**: Offset `0`, 1024 bytes (32 command headers, 32 bytes each). 1 KiB aligned.
- **Received FIS Area**: Offset `1024`, 256 bytes. 256-byte aligned.
- **Command Table 0**: Offset `1280`, 384 bytes. 128-byte aligned.

## 2. Command Header Configuration
- `cfl`: Command FIS Length in Dwords (5 for Host-to-Device FIS).
- `w`: 0 for read, 1 for write (always 0 in ELSEA OS read-only driver).
- `prdtl`: Number of entries in Physical Region Descriptor Table.
- `ctba` / `ctbau`: 64-bit physical pointer to Command Table 0.

## 3. Physical Region Descriptor Table (PRDT)
Each 16-byte PRDT entry encodes:
- `dba` / `dbau`: 64-bit buffer physical address.
- `dbc`: 22-bit byte count (0-based: byte length - 1).
- `i`: Interrupt on completion flag (set on terminal entry).

## 4. Alignment & Boundary Guarantees
- Physical addresses are checked for 2-byte alignment per AHCI spec.
- Data transfers exceeding 4 MiB per entry are split into multiple PRDT entries.
- Memory structures are zeroed and verified via `ahci_dma_test()`.
