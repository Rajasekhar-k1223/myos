# ELSEA OS Sprint 5 Phase 8: Partition Discovery Manager

## 1. Subsystem Architecture
The partition discovery manager (`src/arch/x86_64/storage/partition_manager64.c / .h`) scans all registered block devices and parses partition tables using IEEE 802.3 CRC32 verification.

## 2. GPT Verification Workflow
1. **Protective MBR (LBA 0)**:
   - Validates boot signature `0x55, 0xAA` at offset 510.
   - Detects partition record with System ID `0xEE`.
2. **GPT Header (LBA 1)**:
   - Validates signature `"EFI PART"` (8 bytes).
   - Validates header size (92..512 bytes).
   - Verifies Header CRC32 against standard IEEE 802.3 polynomial (`0xEDB88320`). Test vector `"123456789"` verified to match `0xCBF43926`.
3. **Partition Entry Array**:
   - Reads partition array starting at `partition_entry_lba`.
   - Computes CRC32 over `num_partition_entries * sizeof_partition_entry` and compares with `partition_entry_array_crc32`.
4. **Boundary Validation**:
   - Verifies `start_lba >= first_usable_lba` and `end_lba <= last_usable_lba` and `end_lba < dev->sector_count`.
   - Maps ESP (`s_esp_guid`) and Linux Filesystem (`s_linux_fs_guid`).
   - Gracefully reports unknown or unsupported partition types without failure.
