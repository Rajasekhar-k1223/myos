# ELSEA OS Sprint 5 Phase 7: Failure Recovery, Bounds & Safety Hardening

## 1. Overview
Sprint 5 Phase 7 enforces strict defensive programming across all AHCI SATA layers, including hardware discovery, memory-mapped I/O, DMA buffers, command timeouts, bounds validation, and block-device safety.

## 2. Strict Read-Only Storage Enforcement
- **Block Device Write Rejection**: The `ahci_block_write()` interface strictly rejects all write operations, returning `BLOCK_ERR_READONLY (-5)`.
- **Zero Disk Writes**: No ATA write commands (`WRITE DMA EXT` 0x35, `WRITE DMA` 0xCA, `WRITE SECTORS` 0x30, etc.) are implemented or accessible.
- **Physical Disk Protection**: Prevents accidental corruption of GPT headers, partition tables, filesystems, or host system partitions during live UEFI hardware testing.

## 3. Command Timeouts and Bounded Polling
- **Synchronous Command Timeout**: All command submissions to `ahci_issue_command_wait()` enforce a 50,000-iteration bounded polling loop.
- **Port Reset Timeout**: Port stop/start (`PxCMD.ST`, `PxCMD.FRE`) and COMRESET transitions are bounded to prevent indefinite kernel hangs on unresponsive or disconnected SATA ports.
- **HBA Reset Timeout**: `GHC.HR` polling enforces bounded execution. If the controller fails to clear `HR`, initialization safely aborts and logs an error without panicking the kernel.

## 4. Bounds and Buffer Validation
- **LBA Range Checks**: `ahci_block_read()` validates `lba + count <= disk->total_sectors`. Out-of-bounds requests immediately return `BLOCK_ERR_BOUNDS (-2)`.
- **Null Pointer Checks**: All public and internal functions validate pointer arguments before dereferencing, returning appropriate error codes (`BLOCK_ERR_PARAM = -4`, `AHCI_ERR_INVALID_PARAM = -1`).
- **DMA Alignment**: Command list (1 KiB), Received FIS (256 B), and Command Table (128 B) physical allocations enforce strict specification alignments.
- **Chunked DMA Transfers**: Block reads exceeding the 64 KiB DMA bounce buffer size (128 sectors of 512 bytes) are automatically partitioned into contiguous chunks, preventing PRDT overflow.

## 5. Graceful Fallback When AHCI is Absent
- When running in an environment without an AHCI controller (e.g. NVMe-only systems, legacy IDE setups, or VMs without AHCI adapters):
  - `ahci64_init()` detects absence of Class `0x01` Subclass `0x06` Prog-IF `0x01`.
  - Sets `state.present = false`, logs informational status, and returns `AHCI_SUCCESS`.
  - The kernel proceeds normally to userspace and desktop without panics or blocking other drivers.
