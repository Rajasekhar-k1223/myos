# ELSEA OS Sprint 5 Phase 6: GPT Partition Discovery

## 1. Overview
The NVMe block device `nvme0n1` integrates with `partition64_inspect()` to parse disk partition metadata.

## 2. Partition Parsing Sequence
1. **LBA 0 (Protective MBR)**:
   - Validates `0x55AA` boot signature.
   - Inspects MBR partition entries for partition type `0xEE` (EFI Protective).
2. **LBA 1 (GPT Header)**:
   - Validates `EFI PART` 8-byte signature (`0x5452415020494645ULL`).
   - Validates header size (typically 92 bytes).
   - Validates GPT Header CRC32.
   - Extracts Partition Entry LBA (typically LBA 2), number of partition entries (typically 128), and size of each entry (128 bytes).
3. **LBA 2+ (GPT Entries)**:
   - Inspects partition type GUIDs.
   - Matches Linux Filesystem GUID: `0FC63DAF-8483-4772-8E79-3D69D8477DE4`.
   - Records starting LBA, ending LBA, and partition index.
   - Automatically designates detected Linux EXT2/3/4 partitions for root verification.
