# Phase 6 vs Phase 6.1 Artifact Hash Comparison (Sprint 4 Phase 6.2)

## 1. Overview
This report provides an itemized cryptographic hash comparison between the artifacts published in Sprint 4 Phase 6 and the audited artifacts published in Sprint 4 Phase 6.1.

## 2. Cryptographic Checksum Comparison Matrix

| Release Artifact | Phase 6 Declared Hash (`6674d5c`) | Phase 6.1 Declared Hash (`44b6fe1`) | Status & Category |
| :--- | :--- | :--- | :---: |
| `kernel64.bin` | `759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847` | `759e77424c621625a45f35b05f05db0f1b004cb90563eb1bf1528e2594f30847` | **100% IDENTICAL** |
| `kernel64.elf` | `935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683` | `935b0878d11de307025e6fa9abdc24c1530176d5d89f1ed721772a5195b6b683` | **100% IDENTICAL** |
| `elsea.bin` | *(Not present in Phase 6 manifest; existed as elsea32.bin)* | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | **CANONICAL ENTRY** |
| `elsea32.bin` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | `ec96358556e907ce99946cd2e9fa69ba501017753583de93c3638848d28c30f4` | **100% IDENTICAL** |
| `initrd64.tar` | `04a1ba2be4be6b3d4892cc8fa901d99222bc1dac4f483f93e539d76bfe080630` | `784f8e0f0414ed0e3806d4c6334f9ecf6964a010d43e043bf232bb6297020d24` | **CHANGED (TAR TIMESTAMP)** |
| `BOOTX64.EFI` | `be587d5399ce7b161b5e7641aee0b8dfc3e94f87ddc2ef891e6ceabfa2ff50ff` | `85b0200fd584b33da84ee0ba69988ec8899afc64b31519de56e1c0bd7768dd55` | **CHANGED (EMBEDDED TAR)** |
| `elseaos-2.0.0-rc1-x86_64-uefi.img` | `b8872d351cd4e1dae09bbe784289c8b10593cc85375af324c4dac84375f39ceb` | `32a70e1e5e770d2e3c1947ee4cfbadce64a4b63934a4b5c46d41491c09b89db7` | **CHANGED (FS METADATA)** |
| `elseaos-2.0.0-rc1-i386-bios.iso` | `7199516c2f9d0917aeff9cf2c340f6e9eb1844be197cb84b49ac9da85007310b` | `3c329934b33e228496489693285c31676cdb6421d6ec56200d47408d94686f11` | **CHANGED (ISO TIMESTAMP)** |

---

## 3. High-Level Summary of Findings
1. **Identical Core Binaries**:
   All compiled executable machine code (`kernel64.bin`, `kernel64.elf`, `elsea.bin`, `elsea32.bin`) is bit-for-bit identical between Phase 6 and Phase 6.1.
2. **Changed Composite Artifacts**:
   The four composite archive/disk/image artifacts changed because `make release` was re-invoked in Phase 6.1 to incorporate the `elsea.bin` naming resolution.
   None of the differences represent altered source code or functional changes.
