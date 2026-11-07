# ELSEA OS Sprint 5 Phase 7: GPT & Dynamic EXT2 Superblock Integration

## 1. GPT Partition Discovery
Discovered AHCI disks pass through `partition64_inspect()`:
1. Validates protective MBR signature `0x55AA` and type `0xEE`.
2. Validates GPT Header `EFI PART` and CRC32 checksums.
3. Inspects Partition Table entries for Linux Filesystem GUID (`0FC63DAF-8483-4772-8E79-3D69D8477DE4`).

## 2. Dynamic EXT2 Superblock Calculation
In compliance with the prompt's explicit requirement:
> "The EXT2 superblock begins 1,024 bytes from the beginning of the filesystem partition.
> Calculate the corresponding device LBA and byte offset using the actual logical sector size. Do not hardcode partition_start + 2 for all devices."

The driver calculates:
```c
uint32_t sec_size = s_bdevs[disk_idx].sector_size;
if (sec_size == 0) sec_size = 512;

uint64_t sb_lba_offset  = 1024 / sec_size;
uint32_t sb_byte_offset = 1024 % sec_size;
uint64_t target_lba     = start_lba + sb_lba_offset;
```
For 512-byte sectors:
- `sb_lba_offset = 1024 / 512 = 2`
- `sb_byte_offset = 1024 % 512 = 0`
- `target_lba = 2048 + 2 = 2050`
For 4096-byte sectors (4Kn):
- `sb_lba_offset = 1024 / 4096 = 0`
- `sb_byte_offset = 1024 % 4096 = 1024`
- `target_lba = 2048 + 0 = 2048`

The driver validates `sb->s_magic == 0xEF53` (`EXT2_SUPER_MAGIC`), block count, and inode count.
Mounting is restricted to read-only access.
