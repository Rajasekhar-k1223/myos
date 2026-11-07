# ELSEA OS Sprint 5 Phase 6: Read-Only Block Driver & Security Policy

## 1. Unified Block Layer Registration
- **Device Node**: `nvme0n1`
- **Device Type**: `BLOCK_DEV_NVME` (Value: 3)
- **Sector Size**: Negotiated from namespace active LBA format (512 or 4096 bytes).
- **Driver Interface**: Implements `block_device_ops_t` (`read`, `write`, `flush`, `identify`).

## 2. Strict Read-Only Policy Enforcement
Per Sprint 5 Phase 6 requirements:
- `dev->read_only = true`.
- Any call to `ops->write(dev, lba, count, buf)` immediately aborts without issuing any NVMe command:
  ```c
  serial64_printf("[NVME64] Write rejected: Device '%s' is READ-ONLY (LBA=%u, count=%u)\n", ...);
  return BLOCK_ERR_READONLY; /* -5 */
  ```
- NVMe Write (`opcode 0x01`), Format NVM (`opcode 0x80`), and Sanitize commands are entirely omitted from the driver binary.

## 3. Bounce Buffer & Chunking
- A dedicated 64 KiB page-aligned physical DMA bounce buffer is allocated during `nvme_block_init()`.
- Transfers larger than the bounce buffer are automatically divided into bounded chunks.
- Data is received into the bounce buffer via NVMe Read (`opcode 0x02`) and copied to the caller's memory.
- Bounds checking validates LBA arithmetic and total capacity, preventing buffer overruns.
