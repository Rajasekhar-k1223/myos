# SHA256 Integrity Verification Audit (Sprint 4 Phase 6.1)

## 1. Overview
This report documents the independent cryptographic verification of all artifacts published under `release/elsea-os-2.0.0-rc1/`.
All hashes were calculated independently using standard Linux `sha256sum` utility directly against the files in the release tree.

## 2. Checksum Verification Matrix

| Release Artifact | Declared Hash (`SHA256SUMS.txt`) | Independently Computed Actual Hash | Match Status |
| :--- | :--- | :--- | :---: |
| `elseaos-2.0.0-rc1-x86_64-uefi.img` | `32a70e1e5e770d2e3c1947ee4cfbadce64a4b63934a4b5c46d41491c09b89db7` | `32a70e1e5e770d2e3c1947ee4cfbadce64a4b63934a4b5c46d41491c09b89db7` | **MATCH (OK)** |
| `elseaos-2.0.0-rc1-i386-bios.iso` | `3c329934b33e228496489693285c31676cdb6421d6ec56200d47408d94686f11` | `3c329934b33e228496489693285c31676cdb6421d6ec56200d47408d94686f11` | **MATCH (OK)** |
| `BOOTX64.EFI` | `85b0200fd584b33da84ee0ba69988ec8899afc64b31519de56e1c0bd7768dd55` | `85b0200fd584b33da84ee0ba69988ec8899afc64b31519de56e1c0bd7768dd55` | **MATCH (OK)** |
| `kernel64.bin` | `759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847` | `759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847` | **MATCH (OK)** |
| `kernel64.elf` | `935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683` | `935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683` | **MATCH (OK)** |
| `initrd64.tar` | `784f8e0f0414ed0e3806d4c6334f9ecf6964a010d43e043bf232bb6297020d24` | `784f8e0f0414ed0e3806d4c6334f9ecf6964a010d43e043bf232bb6297020d24` | **MATCH (OK)** |
| `elsea.bin` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | **MATCH (OK)** |
| `elsea32.bin` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | **MATCH (OK)** |

---

## 3. Verification Command Output
Executing `sha256sum -c SHA256SUMS.txt` inside `release/elsea-os-2.0.0-rc1/`:
```text
elseaos-2.0.0-rc1-x86_64-uefi.img: OK
elseaos-2.0.0-rc1-i386-bios.iso: OK
BOOTX64.EFI: OK
kernel64.bin: OK
kernel64.elf: OK
initrd64.tar: OK
elsea.bin: OK
elsea32.bin: OK
```
- Exit code: `0`
- Zero hash mismatches
- Zero missing files
- Zero duplicate entries

