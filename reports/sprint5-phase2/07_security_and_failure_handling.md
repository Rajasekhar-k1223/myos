# ELSEA OS – Sprint 5 Phase 2: Report 07
# Hardware Discovery Security & Failure Handling

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Compliance Standard:** Kernel Security, Memory Isolation & Resilient Hardware Discovery  

---

## 1. Security Architecture & Threat Model

Hardware discovery interacts directly with low-level CPU MSRs, firmware-allocated tables, and hardware register buses. Defective firmware or malicious inputs (such as corrupt ACPI tables or spoofed PCI configurations) could theoretically trigger kernel panics, infinite loops, or memory overwrites.
ELSEA OS Phase 2 implements strict defensive programming across all discovery layers.

---

## 2. Defensive Controls by Subsystem

### 2.1 PCI / PCIe Security Controls
1. **Read-Only Discovery Guarantee:** `pci64` exclusively invokes `pci64_read_config_32()`. Zero PCI configuration write operations (`outl` / `pci_write_config`) are executed during bus scanning.
2. **Safe Absence Handling:** When scanning non-existent device locations (e.g. Bus 254, Slot 31), the host bridge returns `0xFFFFFFFF`. `pci64` checks for `0xFFFF` and `0x0000`, immediately bypassing unpopulated slots without accessing invalid memory.
3. **BAR Decoding without Register Modification:** Traditional sizing involves writing `0xFFFFFFFF` to BAR registers. `pci64` eliminates this risk by inspecting existing bitmasks (`bar_val & 0x01`, `(bar_val >> 1) & 0x03`) without altering firmware allocations.

### 2.2 ACPI Parser Security & Bounds Enforcement
1. **RSDP Signature & Double Checksum Verification:**
   - Byte-level signature check: exactly matches `"RSD PTR "`.
   - V1 Checksum: 20-byte sum verified.
   - V2 Extended Checksum: 36-byte sum verified.
   - A corrupt checksum causes immediate safe rejection.
2. **Table Length Boundaries:**
   - Every SDT header length is verified against minimum expected structure size.
   - Pointers outside mapped physical bounds are rejected.
3. **MADT Malformed Entry Guard:**
   - Many OS crashes on defective firmware stem from buggy MADT entries with `entry_len == 0`, causing infinite loops.
   - `acpi64.c` enforces:
     ```c
     if (entry_len < 2 || offset + entry_len > hdr->length) {
         serial64_printf("[ACPI64] WARNING: Malformed MADT entry at offset 0x%x (len %d)\n", offset, entry_len);
         break;
     }
     ```
     This safely halts parsing of the corrupted table without freezing the kernel.

### 2.3 Dynamic MMIO Memory Protection
1. **Arithmetic Overflow Detection:**
   ```c
   if (physical_address + size < physical_address) return -1;
   ```
   Guards against 64-bit integer wraparound attacks.
2. **Overlap Rejection:**
   - Prevents conflicting device allocations from mapping over already-active MMIO regions.
3. **Kernel-Space Isolation:**
   - All dynamic MMIO pages are tagged with `VMM_FLAG_NO_EXECUTE` and omit `VMM_FLAG_USER`. Userspace Ring 3 applications cannot access or request raw physical MMIO mappings.

---

## 3. Failure Containment & Desktop Boot Continuity

A critical design requirement was that **hardware discovery failures must never prevent the operating system from booting into the graphical desktop**:
- If ACPI tables are absent or corrupt, the kernel logs warnings, disables APIC/ECAM, and continues booting using standard Port I/O and PIT timer.
- If PCI devices are unpopulated, the kernel logs the count and proceeds.
- In all virtual tests, the desktop compositor (`desktop64.elf`) and PID 1 (`init64.elf`) initialized and ran to completion regardless of firmware warnings.
