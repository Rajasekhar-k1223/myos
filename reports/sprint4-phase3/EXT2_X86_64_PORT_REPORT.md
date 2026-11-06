# ELSEA OS – Sprint 4 Phase 3 Report
# Native 64-Bit EXT2 Filesystem Driver Port

## 1. Overview

The native 64-bit EXT2 filesystem driver (`src/shared/ext2/ext2.c` and `src/shared/ext2/ext2.h`) represents a complete long-mode reimplementation of the Second Extended Filesystem. It operates in 64-bit ring 0 without relying on 32-bit segmentation, virtual 8086 mode, or host library code.

## 2. Superblock & Block Group Descriptors

1. **Superblock Parsing:**
   - Reads 1024 bytes at offset 1024 bytes (LBA 2 relative to partition start).
   - Validates `s_magic == 0xEF53`.
   - Computes block size: `1024 << s_log_block_size` (1024 bytes in our standard distribution).
   - Computes number of block groups: `(s_blocks_count + s_blocks_per_group - 1) / s_blocks_per_group` (24 groups on 185 MiB root partition).
2. **BGD Table Ingestion:**
   - Allocates memory for descriptor table via `kmalloc64`.
   - Reads all BGD blocks starting at block 2 (for 1024-byte block size).
   - Validates block bitmap, inode bitmap, and inode table locations for each block group.

## 3. Inode Management & File Operations

1. **Inode Read/Write (`ext2_read_inode` / `ext2_write_inode`):**
   - Translates 1-based inode numbers to `(group, index)` coordinates:
     - `group = (ino - 1) / s_inodes_per_group`
     - `index = (ino - 1) % s_inodes_per_group`
   - Inode table block: `bg_inode_table + ((index * inode_size) / block_size)`.
   - Offset within block: `(index * inode_size) % block_size`.
2. **Block Allocation & Freeing:**
   - `ext2_alloc_block` scans the block bitmap for the first clear bit, marks it 1, decrements free block counters in both BGD and superblock, writes the updated bitmap, and zeroes the physical block on disk.
   - `ext2_free_block` clears the corresponding bit in the group's block bitmap and increments free block counters.
3. **Inode Allocation & Zeroing on Free:**
   - `ext2_alloc_inode` finds free inode in inode bitmap and marks it allocated.
   - `ext2_free_inode` clears the bitmap bit and explicitly writes an empty `ext2_inode_t` with `i_links_count = 0` to disk, ensuring `e2fsck` Pass 4 reference-count verification passes cleanly.
4. **Directory Operations (`ext2_add_dir_entry`, `ext2_64_mkdir`, `ext2_64_unlink`):**
   - Directory entries follow variable-length records aligned to 4 bytes:
     `rec_len = 8 + ((name_len + 3) & ~3)`.
   - `mkdir` initializes `.` (pointing to self) and `..` (pointing to parent), increments parent `i_links_count`, and increments `bg_used_dirs_count`.
   - `unlink` merges adjacent records (`prev->rec_len += entry->rec_len`) to prevent directory fragmentation, decrements `bg_used_dirs_count` if removing a directory, and frees allocated data blocks.

## 4. Filesystem Synchronization (`ext2_64_sync`)

- Writes updated primary superblock to LBA 2 (with `s_state = 1` clean).
- Writes updated Block Group Descriptor table.
- Issues ATA hardware cache flush (`FLUSH CACHE`).

## 5. Verification Results (Test C)

- `C.1 EXT2 filesystem mounted and active`: PASS
- `C.2 Root directory readdir parsed`: PASS
- `C.3 Directory creation (mkdir /testdir)`: PASS
- `C.4 File creation with data blocks (/testdir/hello64.txt)`: PASS
- `C.5 Read-back byte integrity verification`: PASS
- `C.6 File unlink and block release`: PASS
- `C.7 Superblock and bitmap sync to storage`: PASS

