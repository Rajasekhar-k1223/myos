# Release Manifest & Provenance Verification (Sprint 4 Phase 6.2)

## 1. Overview
This report audits the integrity of the published release manifest (`SHA256SUMS.txt`), verifies metadata completeness, and inspects the linkage between the release artifacts and the underlying source repository.

## 2. Manifest Schema & Content Verification

### 2.1 Authoritative Manifest Contents (`release/elsea-os-2.0.0-rc1/SHA256SUMS.txt`)
```text
32a70e1e5e770d2e3c1947ee4cfbadce64a4b63934a4b5c46d41491c09b89db7  elseaos-2.0.0-rc1-x86_64-uefi.img
3c329934b33e228496489693285c31676cdb6421d6ec56200d47408d94686f11  elseaos-2.0.0-rc1-i386-bios.iso
85b0200fd584b33da84ee0ba69988ec8899afc64b31519de56e1c0bd7768dd55  BOOTX64.EFI
759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847  kernel64.bin
935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683  kernel64.elf
784f8e0f0414ed0e3806d4c6334f9ecf6964a010d43e043bf232bb6297020d24  initrd64.tar
ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4  elsea.bin
ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4  elsea32.bin
```

### 2.2 Manifest Integrity Verification
1. **Filename Accuracy**:
   - Every file listed in `SHA256SUMS.txt` exists directly within `release/elsea-os-2.0.0-rc1/`.
   - Zero missing files.
   - Zero extraneous files (e.g., `SHA256SUMS.txt` does not hash itself or `RELEASE_NOTES.md`).
2. **Cryptographic Validation**:
   - `sha256sum -c SHA256SUMS.txt` executed inside `release/elsea-os-2.0.0-rc1/` returns **exit code 0** with all 8 files marked **OK**.
3. **Dual-Boot Naming Verification**:
   - `elsea.bin` (authoritative) and `elsea32.bin` (alias) are both explicitly listed with identical hashes (`ec96358556e9...`).

---

## 3. Provenance Metadata Linkage
- **Source Revision**: `81f3f03c4a6cd911d401e8ed8cba8c34d25d35b9`
- **Compiler**: GCC 13.3.0
- **Linker**: GNU ld 2.42
- **Build Target**: Dual-Boot x86-64 (UEFI) & i386 (Legacy BIOS)
- **Certification Test Report**: `reports/sprint4-phase6.1/certification_summary.md`
- **Test Scorecard**: 100% pass rate (49/49 integration tests, 22/22 audit tests).
