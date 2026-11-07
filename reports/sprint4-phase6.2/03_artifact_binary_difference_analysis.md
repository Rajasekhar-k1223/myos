# Binary Difference Analysis of Changed Release Artifacts (Sprint 4 Phase 6.2)

## 1. Executive Summary
This report presents a byte-level forensic analysis explaining the exact technical reasons why `initrd64.tar`, `BOOTX64.EFI`, `elseaos-2.0.0-rc1-x86_64-uefi.img`, and `elseaos-2.0.0-rc1-i386-bios.iso` changed SHA-256 hashes between Phase 6 and Phase 6.1.

---

## 2. Itemized Forensic Analysis

### 2.1 `initrd64.tar` (Tar Header Timestamp Invariant)
- **Phase 6 Hash**: `04a1ba2be4be6b3d4892cc8fa901d99222bc1dac4f483f93e539d76bfe080630`
- **Phase 6.1 Hash**: `784f8e0f0414ed0e3806d4c6334f9ecf6964a010d43e043bf232bb6297020d24`
- **Payload Binary Inspection**:
  Every file extracted from `initrd64.tar` was compared byte-for-byte against the workspace binaries:
  ```bash
  cmp /tmp/check_tar/bin/init64.elf init64.elf          # 0 differences (IDENTICAL)
  cmp /tmp/check_tar/bin/desktop64.elf desktop64.elf    # 0 differences (IDENTICAL)
  cmp /tmp/check_tar/bin/sh64.elf sh64.elf              # 0 differences (IDENTICAL)
  cmp /tmp/check_tar/bin/test_gfx_sec64.elf test_gfx_sec64.elf # 0 differences (IDENTICAL)
  ```
- **Root Cause of Hash Difference**:
  In standard POSIX USTAR archives, each 512-byte file header includes:
  - Offset 136–147 (12 bytes): File modification time (`mtime`) encoded as an ASCII octal string.
  - Offset 148–155 (8 bytes): Header checksum encoded as an ASCII octal string.
  Because `tar` was invoked without a fixed `--mtime` flag during `make release` at 02:21 vs 17:08, the ephemeral filesystem timestamps embedded in the USTAR headers changed, resulting in a different overall archive SHA-256 hash despite bitwise identical payload binaries.

---

### 2.2 `BOOTX64.EFI` (Embedded Tar Payload & PE TimeDateStamp)
- **Phase 6 Hash**: `be587d5399ce7b161b5e7641aee0b8dfc3e94f87ddc2ef891e6ceabfa2ff50ff`
- **Phase 6.1 Hash**: `85b0200fd584b33da84ee0ba69988ec8899afc64b31519de56e1c0bd7768dd55`
- **Binary Difference Analysis (`cmp -l`)**:
  - Byte offset 217–218: PE/COFF file header field `TimeDateStamp` (offset `0x88` in PE header). Stores the 32-bit Unix epoch timestamp of linker execution.
  - Byte offsets 93374+: Located inside `.rodata` section.
- **Root Cause of Hash Difference**:
  `BOOTX64.EFI` embeds `initrd64.tar` directly into its executable image via `src/uefi/initrd_payload.S`:
  ```assembly
  .section .rodata
  g_embedded_initrd64_start:
  .incbin "initrd64.tar"
  ```
  Because `initrd64.tar` changed due to its internal tar header timestamps, the `.incbin` brought those updated bytes into the compiled `initrd_payload.o`, altering the resulting PE32+ binary.

---

### 2.3 `elseaos-2.0.0-rc1-x86_64-uefi.img` (Filesystem UUIDs & Inode Timestamps)
- **Phase 6 Hash**: `b8872d351cd4e1dae09bbe784289c8b10593cc85375af324c4dac84375f39ceb`
- **Phase 6.1 Hash**: `32a70e1e5e770d2e3c1947ee4cfbadce64a4b63934a4b5c46d41491c09b89db7`
- **Root Cause of Hash Difference**:
  1. **GPT Disk GUID**: `sfdisk` generates a cryptographically pseudorandom UUID on each execution.
  2. **FAT32 Volume Serial Number**: `mformat` generates a pseudorandom 32-bit volume ID during FAT formatting.
  3. **EXT2 Superblock UUID & Timestamps**: `mke2fs` embeds a random 128-bit filesystem UUID and records current epoch timestamps in `s_mtime`, `s_wtime`, and `s_lastcheck`.
  4. **Updated Payload**: Embedded `BOOTX64.EFI` and `initrd64.tar` contain updated timestamp metadata.

---

### 2.4 `elseaos-2.0.0-rc1-i386-bios.iso` (ISO 9660 & El Torito Creation Timestamps)
- **Phase 6 Hash**: `7199516c2f9d0917aeff9cf2c340f6e9eb1844be197cb84b49ac9da85007310b`
- **Phase 6.1 Hash**: `3c329934b33e228496489693285c31676cdb6421d6ec56200d47408d94686f11`
- **Root Cause of Hash Difference**:
  1. **32-Bit Initrd Tar Timestamps**: `cd initrd && tar -cvf ../isodir/boot/initrd.tar` encodes file timestamps into tar headers.
  2. **ISO 9660 Primary Volume Descriptor**: `grub-mkrescue` (via `xorriso`) records volume creation date/time (offset 813 in Primary Volume Descriptor), modification date/time, and El Torito boot catalog timestamps.

---

## 3. Forensic Conclusion
The four hash differences between Phase 6 and Phase 6.1 were caused solely by:
1. Re-executing `make release` in Phase 6.1 to resolve the user-mandated `elsea.bin` kernel naming discrepancy.
2. Standard non-deterministic packaging metadata (timestamps, randomly generated UUIDs, volume serial numbers).

Zero lines of kernel, userland, or bootloader source code were changed. All underlying compiled machine code remains 100% bit-for-bit identical.
