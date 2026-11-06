# ELSEA OS – Sprint 4 Phase 3 Report
# USTAR Initial RAM Disk Filesystem Driver (64-Bit)

## 1. Overview

The 64-bit TAR driver (`src/shared/tar/tar.c` and `src/shared/tar/tar.h`) provides read-only directory traversal and file extraction for POSIX USTAR archives located in physical memory.

## 2. Header Structure

```c
typedef struct {
    char name[100];
    char mode[8];
    char uid[8];
    char gid[8];
    char size[12];
    char mtime[12];
    char chksum[8];
    char typeflag;
    char linkname[100];
    char magic[6];     /* "ustar\0" or "ustar " */
    char version[2];
    char uname[32];
    char gname[32];
    char devmajor[8];
    char devminor[8];
    char prefix[155];
} __attribute__((packed)) tar_header_t;
```

## 3. Operational Implementation

1. **Archive Validation (`tar64_init`):**
   - Validates that magic matches `ustar` at offset 257.
   - Computes header checksum (sum of all header bytes with checksum field treated as ASCII spaces) and compares with `chksum`.
   - Bounds check ensures parsing does not exceed `size_bytes`.
2. **File Lookup (`tar64_lookup`):**
   - Strips leading `./` or `/` from query and archive record names.
   - Computes record octal size.
   - Aligns subsequent header offsets to 512-byte block boundaries (`(size + 511) & ~511ULL`).
   - Identifies regular files versus directories (`typeflag == '5'` or trailing `/`).
3. **Safe Bounded Read (`tar64_read`):**
   - Bounds read length to file size minus offset.
   - Directly copies memory from identity-mapped long-mode addresses into destination buffer.
4. **Directory Traversal (`tar64_readdir`):**
   - Matches directory subpath prefixes and extracts immediate children.
   - Deduplicates multiple directory entries.

## 4. Test Results

In `fs_tests64.c`, Test A executed with 100% success:
- `A.1 USTAR archive format recognized`: PASS
- `A.2 Initial file lookup in archive (/about.txt)`: PASS
- `A.3 Nonexistent file returns not-found`: PASS
- `A.4 Safe bounded read from initrd`: PASS

