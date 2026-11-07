# ELSEA OS Sprint 5 Phase 8: NVMe and AHCI Multi-Backend Integration

## 1. Multi-Backend Coexistence
ELSEA OS Phase 8 enables seamless concurrent operation of PCIe NVMe (`nvme0n1`) and PCI AHCI SATA (`ahci0`) devices under the unified block-device layer.

## 2. Resource Independence Matrix
| Subsystem Resource | PCIe NVMe Controller | PCI AHCI SATA Controller |
|---|---|---|
| PCI Base Class | `0x01` (Mass Storage) | `0x01` (Mass Storage) |
| PCI Subclass | `0x08` (Non-Volatile Memory) | `0x06` (SATA) |
| PCI Prog-IF | `0x02` (NVM Express 1.3/1.4) | `0x01` (AHCI 1.0) |
| Base Address Register | BAR0 (64-bit MMIO) | BAR5 / ABAR (64-bit MMIO) |
| Memory Management | Admin/IO SQ/CQ Rings & PRPs | Command List, Received FIS & PRDT |
| DMA Bounce Buffer | 64 KiB Aligned Contiguous DMA | 64 KiB Aligned Contiguous DMA |
| Read Protocol | NVMe Read (Opcode 0x02) | ATA READ DMA EXT (Opcode 0x25) |
| Write Gate | `BLOCK_ERR_READONLY (-5)` | `BLOCK_ERR_READONLY (-5)` |
| Block Device Name | `nvme0n1` | `ahci0` |

Both backends initialize independently, map uncached MMIO windows without conflict, allocate separate DMA structures, and expose identical read-only block device abstractions to the partition manager and filesystem prober.
