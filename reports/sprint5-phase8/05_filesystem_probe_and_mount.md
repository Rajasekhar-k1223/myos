# ELSEA OS Sprint 5 Phase 8: Filesystem Probing and Mounting Engine

## 1. Subsystem Architecture
The filesystem probing engine (`src/arch/x86_64/storage/fs_probe64.c / .h`) examines candidate partitions across all discovered disks to identify valid EXT2 filesystems.

## 2. 10-Step Probing and Mounting Protocol
For every discovered partition entry:
1. **Partition Boundaries**: Validates `start_lba < dev->sector_count && end_lba < dev->sector_count`.
2. **Superblock Location**: Reads superblock at offset 1,024 bytes using dynamic sector arithmetic:
   `target_lba = start_lba + (1024 / sector_size)`
3. **Magic Number**: Checks `sb->s_magic == 0xEF53` (`EXT2_SUPER_MAGIC`). Rejects non-EXT2 partitions.
4. **Block Size & Geometry**: Validates `block_size = 1024 << sb->s_log_block_size` in range 1024..65536 bytes.
5. **Group Descriptor Bounds**: Computes `bgd_count = (blocks + blocks_per_group - 1) / blocks_per_group`.
6. **Inode & Block Counts**: Verifies `free_blocks <= total_blocks` and `free_inodes <= total_inodes`.
7. **Metadata Check**: Extracts volume label and checks filesystem state.
8. **Staged Read-Only Mount**: Tests temporary mount with zero disk writes.
9. **Hierarchy Verification**: Confirms presence of root directories (`/bin`, `/etc`, `/boot`, `/var`).
10. **Candidate Scoring**: Evaluates candidate suitability and assigns ranking score:
    - Base score: +50
    - Linux FS type: +20
    - NVMe/AHCI preferred backend: +15
    - Verified root hierarchy: +100
