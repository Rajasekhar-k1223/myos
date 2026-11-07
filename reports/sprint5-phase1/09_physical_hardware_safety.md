# ELSEA OS – Sprint 5 Phase 1: Report 09
# Physical Hardware Safety & Non-Destructive Guardrails

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Compliance Standard:** Mandatory Hardware Safety Protocol (Sprint 5 Phase 1)  

---

## 1. Safety Policy & Mandatory Restrictions

To prevent accidental data loss, corruption of the host operating system (Windows), or destruction of internal solid-state drives, the following eight safety restrictions are strictly enforced during Sprint 5 Phase 1 and throughout all automated validation workflows:

1. **PROHIBITION 1: Physical USB Device Writes**  
   Writing, flashing, or dd-copying disk images to physical USB thumb drives or external media is strictly prohibited during Phase 1.
2. **PROHIBITION 2: Physical Drive Formatting**  
   Executing `mkfs`, `mke2fs`, `format`, or any disk partitioning command against host storage devices is strictly prohibited.
3. **PROHIBITION 3: Physical GPT / MBR Alteration**  
   Modifying the Partition Table, GUIDs, or boot sectors of any physical storage device is strictly prohibited.
4. **PROHIBITION 4: Host Operating System Coexistence**  
   Installing ELSEA OS directly onto internal drives or dual-booting alongside Windows without an isolated external medium is strictly prohibited.
5. **PROHIBITION 5: Windows Bootloader & ESP Integrity**  
   Accessing, mounting, copying files into, or deleting entries from the host's physical EFI System Partition (`\EFI\Microsoft\Boot`) or BCD registry is strictly prohibited.
6. **PROHIBITION 6: Firmware & Secure Boot Alteration**  
   Modifying UEFI NVRAM variables, CMOS registers, or Secure Boot certificate databases via programmatic tools is strictly prohibited.
7. **PROHIBITION 7: Internal NVMe / SATA Storage Writes**  
   Writing blocks to internal PCIe NVMe drives or SATA disks is strictly prohibited.
8. **PROHIBITION 8: Guessed Device Selection**  
   Automated tools must never select target disks based on heuristics or assumed device paths (e.g. `/dev/sda`, `/dev/nvme0n1`, `Disk 1`).

---

## 2. Phase 1 Verification of Safety Compliance

During the execution of Sprint 5 Phase 1:
- **Zero Physical Disks Accessed:** Only disposable virtual disk images in `/tmp/` were created and manipulated (`disposable_uefi_s5p1.img`, `disposable_nvme_s5p1.img`, `disposable_ahci_s5p1.img`).
- **Clean Disposal:** All temporary disk images and Unix domain sockets were removed immediately upon test completion.
- **Read-Only Telemetry:** The PowerShell collection script (`scripts/collect_hardware_info.ps1`) utilizes only read-only WMI/CIM queries (`Get-CimInstance`). It performs zero registry modifications, partition changes, or firmware writes.

---

## 3. Protocol for Future Authorized Bare-Metal Flashing

When the project advances to authorized physical hardware testing in a subsequent phase, the operator must adhere to the following strict deployment protocol:

```text
[Operator Flashing Protocol]
Step 1: Explicit human authorization confirmed.
Step 2: Connect a dedicated USB flash drive (minimum 4 GB capacity).
Step 3: Run disk collection utility to obtain exact physical Disk ID and Serial Number.
Step 4: Confirm that the selected drive is removable USB and NOT the internal NVMe drive.
Step 5: Write authoritative release image elseaos-2.0.0-rc1-x86_64-uefi.img using:
        - Rufus (Windows) in "DD Image" mode to verified USB drive ONLY, OR
        - balenaEtcher with target drive lock, OR
        - Linux dd with explicit confirmation of USB target (e.g. of=/dev/sdX oflag=sync).
Step 6: Boot test machine via UEFI One-Time Boot Menu (e.g. F12, F11, or Esc).
Step 7: Do NOT modify internal drive partitions or default UEFI boot order.
```
