# ELSEA OS – Sprint 5 Phase 2: Report 05
# Virtual Memory Manager (VMM64) Dynamic MMIO Implementation

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Module:** `src/arch/x86_64/memory/vmm64.c` / `vmm64.h`  
**Capability:** Dynamic 64-Bit Physical MMIO Virtual Mapping ($<4\text{ GiB}$ & $>4\text{ GiB}$)  

---

## 1. Architectural Need

In previous sprints, VMM64 identity-mapped only the first 4 GiB of physical address space. On modern bare-metal systems with 16 GB, 32 GB, or 64 GB of RAM, PCIe MMIO windows (such as xHCI, NVMe, and GPU BARs) are frequently mapped by firmware above 4 GiB (e.g. at `0x100000000`, `0x400000000`, or higher).
Attempting to read or write registers above 4 GiB without an explicit virtual page mapping triggers an unhandled Page Fault (`#PF`).
In Sprint 5 Phase 2, `vmm64_map_mmio()` was implemented to provide safe, dynamic, on-demand virtual mappings for high physical MMIO registers.

---

## 2. Dynamic MMIO Architecture

```mermaid
flowchart TD
    Req[vmm64_map_mmio phys, size, flags] --> ValCheck{Check Overflow & Size != 0}
    ValCheck -->|Invalid| Reject1[Return -1 EINVAL]
    ValCheck -->|Valid| Align[Align to 4KB Pages & Offset]

    Align --> DedupCheck{Already Active Mapping?}
    DedupCheck -->|Exact Match| ReturnExisting[Return Existing Virt + Offset]
    DedupCheck -->|No| OverlapCheck{Partial Overlap with Other MMIO?}
    OverlapCheck -->|Yes| Reject2[Return -3 EBUSY]
    OverlapCheck -->|No| WinCheck{Exceeds VMM_MMIO_VIRT_END?}
    WinCheck -->|Yes| Reject3[Return -2 ENOMEM]

    WinCheck -->|No| AllocVirt[Allocate Next Virtual Pages]
    AllocVirt --> MapLoop[Map 4KB Pages in Root PML4]
    MapLoop --> SetFlags[Flags: PRESENT + NO_EXECUTE + NO_CACHE + WRITE_THROUGH]
    SetFlags --> Record[Record in s_mmio_table]
    Record --> RetOK[Return 0 SUCCESS]
```

### 2.1 Virtual Address Allocation Space
- **Window Base:** `0xFFFFFF8000000000`
- **Window Limit:** `0xFFFFFF8100000000` (4 GiB virtual address capacity)
- **PML4 Placement:** Resides within PML4 Index 511. Because PML4[511] is cloned to all process page tables, any kernel MMIO mapping created by `vmm64_map_mmio()` is automatically visible across all threads and processes.

### 2.2 Device Cache Attributes
Device registers must never be mapped as ordinary Write-Back RAM. By default:
- `VMM_FLAG_NO_CACHE` (`PCD = 1`)
- `VMM_FLAG_WRITE_THROUGH` (`PWT = 1`)
- `VMM_FLAG_NO_EXECUTE` (`NX = 1`)
This forces the CPU to treat the memory as **Uncacheable (UC)**, guaranteeing that reads and writes strictly reach the PCI device bus without being cached or reordered by the L1/L2/L3 CPU caches.

---

## 3. Dynamic MMIO In-Kernel Verification Suite

The self-test suite `vmm64_test_mmio()` executes 6 controlled unit tests:

```text
[TEST-MMIO] Executing Dynamic MMIO Verification Suite...
[TEST-MMIO 1] PASS: Mapped MMIO below 4G (0xFEE00000 -> 0xFFFFFF8000000000)
[TEST-MMIO 2] PASS: Mapped MMIO above 4G (0x100000000 (8KB) -> 0xFFFFFF8000001000)
[TEST-MMIO 3] PASS: Correct unaligned offset preservation (0xFFFFFF8000003128)
[TEST-MMIO 4] PASS: Rejected integer overflow address
[TEST-MMIO 5] PASS: Rejected zero size mapping request
[TEST-MMIO 6] PASS: Successfully unmapped MMIO region 0xFFFFFF8000001000
[MMIO64] Dynamic MMIO Mapping Suite: 6/6 PASSED
```

### Test Case Descriptions:
1. **Below 4G Mapping:** Verified mapping of physical `0xFEE00000` (Local APIC register base) into the higher-half window.
2. **Above 4G Mapping:** Verified mapping of physical `0x100000000` (4 GiB boundary) across multiple contiguous 4KB pages.
3. **Unaligned Offset Preservation:** Requested `0xFEC00128` (offset `0x128`); verified that the returned virtual address accurately retained `+ 0x128`.
4. **Integer Overflow Guard:** Requested `0xFFFFFFFFFFFFF000` with size `0x2000` (wraps around to zero); rejected cleanly without kernel panic.
5. **Zero Size Guard:** Requested size 0; rejected with `-1`.
6. **Controlled Unmapping:** Successfully unmapped virtual pages and decremented active tracking counters.
