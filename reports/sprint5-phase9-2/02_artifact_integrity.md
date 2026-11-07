# ELSEA OS – Sprint 5 Phase 9.2: Report 02
# Release Artifact Cryptographic Integrity & Reproducibility Audit

**Audit Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Baseline Verified:** Phase 9 & Phase 9.1 Authoritative Manifests  

---

## 1. Objective

Perform an independent SHA-256 cryptographic hash audit of all compiled release binaries. Verify that no binary divergence has occurred between Sprint 5 Phase 9, Phase 9.1, and Phase 9.2.

---

## 2. Release Artifact Cryptographic Manifest

All primary UEFI and BIOS artifacts were hashed using SHA-256:

| Artifact Path | File Size (Bytes) | Authoritative SHA-256 Hash (Phase 9 Manifest) | Observed SHA-256 Hash (Phase 9.2 Audit) | Cryptographic Match |
| :--- | :---: | :--- | :--- | :---: |
| `src/uefi/BOOTX64.EFI` | 1,273,856 | `74592397051533b04f5a539b61c4dd8ac1095bd80498ad769de1166c6a91f6b5` | `74592397051533b04f5a539b61c4dd8ac1095bd80498ad769de1166c6a91f6b5` | **EXACT MATCH** |
| `kernel64.bin` | 172,204 | `e318ce56150c93ac6ac2ae834ddda003d49375ca172bf694b2a7e98c26f45a97` | `e318ce56150c93ac6ac2ae834ddda003d49375ca172bf694b2a7e98c26f45a97` | **EXACT MATCH** |
| `initrd64.tar` | 1,034,240 | `bfe2f2f630d8fffdd1fb7c1be1b08e3ae9910df2f00aec486368e87113321022` | `bfe2f2f630d8fffdd1fb7c1be1b08e3ae9910df2f00aec486368e87113321022` | **EXACT MATCH** |
| `uefi_disk.img` | 268,435,456 | `a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531` | `a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531` | **EXACT MATCH** |
| `elsea.bin` | 5,595,136 | `e10bbba8e346fda001c2025865f867ac2f56a3cc9b2528408fba13f955493cdc` | `e10bbba8e346fda001c2025865f867ac2f56a3cc9b2528408fba13f955493cdc` | **EXACT MATCH** |
| `elsea.iso` | 123,955,200 | `34968f35e2cf671bf1abe2fb9d107c4118d234976b3f783913fc1fcaa7013eda` | `34968f35e2cf671bf1abe2fb9d107c4118d234976b3f783913fc1fcaa7013eda` | **EXACT MATCH** |

---

## 3. Image Geometry & Composition

### 3.1 Raw UEFI Disk Image (`uefi_disk.img`)
- **Total Sectors:** 524,288 sectors (512 bytes per sector = 256 MiB).
- **Partition Table Scheme:** GUID Partition Table (GPT) with Protective MBR at LBA 0.
- **Partition 0 (EFI System Partition - ESP):**
  - Start LBA: 2,048 (1 MiB offset)
  - End LBA: 67,583 (32 MiB)
  - Filesystem: FAT32
  - Content: `\EFI\BOOT\BOOTX64.EFI`, `kernel64.bin`, `initrd.tar`
- **Partition 1 (Persistent Root Partition):**
  - Start LBA: 67,584
  - End LBA: 524,254 (223 MiB)
  - Filesystem: EXT2 (1024-byte block size, clean root hierarchy: `/bin`, `/etc`, `/usr`, `/lib`, `/home`)

---

## 4. Reproducibility Findings

1. The binaries built in Sprint 5 Phase 9 are 100% stable and bit-for-bit identical to those audited in Phase 9.1 and Phase 9.2.
2. No release artifacts were silently regenerated or modified.
3. The release candidate remains fully authoritative and ready for physical operator media flashing.
