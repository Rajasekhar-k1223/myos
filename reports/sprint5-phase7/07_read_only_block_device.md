# ELSEA OS Sprint 5 Phase 7: Read-Only Block Device Integration

## 1. Unified Block Device Layer
Each discovered SATA disk registers with:
- **Device Names**: `ahci0`, `ahci1`, etc.
- **Device Type**: `BLOCK_DEV_AHCI` (Value 2).
- **Logical Sector Size**: From IDENTIFY DEVICE (512 or 4096 bytes).
- **Sector Count**: From 48-bit LBA geometry.

## 2. Strict Read-Only Policy Enforcement
Per Sprint 5 Phase 7 constraints:
- `dev->read_only = true`.
- Any call to `ops->write()` immediately aborts without constructing or issuing any ATA commands:
  ```c
  serial64_printf("[AHCI64] Write rejected: Device '%s' is READ-ONLY (LBA=%u, count=%u)\n", ...);
  return BLOCK_ERR_READONLY; /* -5 */
  ```
- Write commands, Format, Security Erase, and SMART operations are omitted from the driver.

## 3. Bounce Buffer & Bounds Protection
- A 64 KiB contiguous page-aligned physical DMA bounce buffer is allocated per device.
- Large reads are divided into chunks $\le 128$ sectors.
- `block_device_check_bounds()` validates non-zero sector count, 64-bit arithmetic overflow, and device capacity limits, returning `BLOCK_ERR_BOUNDS (-2)` on violation.
