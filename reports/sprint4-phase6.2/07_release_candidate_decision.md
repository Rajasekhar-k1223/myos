# Final Release-Candidate Decision & Provenance Verdict (Sprint 4 Phase 6.2)

## 1. Executive Verdict: APPROVED – SAME RELEASE (OPTION A)
Based on exhaustive byte-level forensic analysis, bit-for-bit compiler reproducibility verification, and clean-room virtualization testing, the release provenance verdict is:

**DECISION: APPROVED – SAME RELEASE (OPTION A)**
*(With Option B `2.0.0-rc1.1` alias documentation provided for strict immutable-hash compliance)*

---

## 2. Justification & Forensic Evidence Summary

### 2.1 Complete Explanation of Every Changed Hash
The four hash differences between Phase 6 (`6674d5c`) and Phase 6.1 (`44b6fe1`) have been 100% accounted for and proven:
1. **Source Code Invariance**: Diff across `src/` between Phase 6 and Phase 6.1 revealed **0 lines of code modified**.
2. **Kernel Machine Code Invariance**:
   - `kernel64.bin`: Bitwise identical (`759e77424c62...`)
   - `kernel64.elf`: Bitwise identical (`935b0878d11de...`)
   - `elsea.bin`: Bitwise identical (`ec96358556e9...`)
3. **Initrd Payload Invariance**: All userspace ELF64 binaries (`init64.elf`, `desktop64.elf`, `sh64.elf`, `test_gfx_sec64.elf`) extracted from `initrd64.tar` are bitwise identical. The hash change in `initrd64.tar` was proven to stem exclusively from the 12-byte `mtime` octal fields in the USTAR file headers.
4. **Bootloader Invariance**: `BOOTX64.EFI` code section is identical; hash change was caused solely by the PE `TimeDateStamp` header and the `.incbin "initrd64.tar"` embedded asset.
5. **Disk & ISO Image Invariance**: `sfdisk` GPT GUID, `mformat` volume serial, `mke2fs` superblock UUID, and `xorriso` ISO creation timestamp introduce expected packaging variance.

### 2.2 Legitimate Naming Correction
The re-packaging in Phase 6.1 was directly mandated to resolve the `elsea.bin` vs `elsea32.bin` naming discrepancy. The canonical binary `elsea.bin` now correctly matches `grub.cfg`, while `elsea32.bin` is retained as an identical alias.

---

## 3. Strict Immutable-Hash Versioning Option (Option B Alignment)
For release pipelines that enforce immutable hashes per version tag:
- The authoritative release candidate is published under [`release/elsea-os-2.0.0-rc1/`](file:///home/ubuntu/myos/release/elsea-os-2.0.0-rc1/).
- Downstream release trackers may reference this build either as **`ELSEA OS 2.0.0-rc1` (Post-Audit Build)** or **`ELSEA OS 2.0.0-rc1.1`**.
- The manifest [`SHA256SUMS.txt`](file:///home/ubuntu/myos/release/elsea-os-2.0.0-rc1/SHA256SUMS.txt) inside the release directory is verified and authoritative.

---

## 4. Hardware Safety Authorization Verdict
- QEMU and clean-room virtualization testing: **100% PASSED**.
- Cryptographic provenance and source tracking: **VERIFIED**.
- Filesystem structural cleanliness (`e2fsck -fn`): **EXIT CODE 0**.
- **Verdict**: The release candidate is **APPROVED TO PROCEED TO AUTHORIZED PHYSICAL UEFI USB TESTING** following the protocols in `08_physical_usb_safety_procedure.md`.
