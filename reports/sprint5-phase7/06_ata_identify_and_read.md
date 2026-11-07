# ELSEA OS Sprint 5 Phase 7: ATA IDENTIFY DEVICE and READ DMA EXT

## 1. ATA IDENTIFY DEVICE (`0xEC`)
- **FIS Construction**:
  - `fis_type = 0x27` (Register H2D)
  - `c = 1` (Command)
  - `command = 0xEC`
- **Response Decoding (512 bytes)**:
  - Model Number (words 27..46, 40 chars byte-swapped).
  - Serial Number (words 10..19, 20 chars byte-swapped).
  - Firmware Revision (words 23..26, 8 chars byte-swapped).
  - 48-bit LBA capability check (Word 83 bit 10).
  - Total 48-bit LBA sector count (Words 100..103).
  - Logical sector size check (Word 106).

## 2. ATA READ DMA EXT (`0x25`)
- **FIS Construction**:
  - `fis_type = 0x27`
  - `c = 1`
  - `command = 0x25`
  - `device = (1 << 6)` (LBA addressing mode)
  - `lba0..lba2`: Low 24 bits of LBA.
  - `lba3..lba5`: High 24 bits of LBA.
  - `countl..counth`: 16-bit sector count.
- **Synchronous Execution**:
  - Command issued into slot 0: `PxCI = 1`.
  - Polled with bounded timeout.
  - Validates `PxIS` for Task File Error Status (`bit 30`) and `PxTFD` for ERR (`bit 0`).
