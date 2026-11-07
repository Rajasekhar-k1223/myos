# ELSEA OS – Sprint 5 Phase 1: Report 04
# UEFI Memory Mapping & Framebuffer Cache Policy Audit

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems:** PMM64 (Physical Memory Manager), VMM64 (Virtual Memory Manager), GOP Framebuffer  
**Target Hardware:** Intel Core Ultra 7 255H with LPDDR5x/DDR5 Memory & Intel Arc Graphics  

---

## 1. Executive Summary

The memory and framebuffer subsystems represent the most mature hardware layers currently present in the native x86-64 kernel. PMM64 successfully ingests UEFI memory descriptors, and VMM64 establishes a 4-level paging environment with GOP framebuffer mapping. However, two architectural limitations must be resolved before reliable bare-metal deployment:
1. **PMM64/VMM64 4 GiB Boundary & Dynamic MMIO:** Physical memory frames and PCI MMIO BARs positioned above 4 GiB cannot currently be dynamically mapped into the virtual address space.
2. **Framebuffer Caching Policy:** Framebuffer pages are currently mapped with `VMM_FLAG_WRITE_THROUGH` (PWT). High-resolution displays on Intel Arc Graphics require **Write-Combining (WC)** caching via the Page Attribute Table (PAT) to prevent rendering bottlenecks.

---

## 2. UEFI Memory Descriptor Audit

In `src/arch/x86_64/memory/pmm64.c`, the kernel processes the memory descriptor array populated by `BOOTX64.EFI`:

```c
typedef struct {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} __attribute__((packed)) efi_desc_t;
```

### 2.1 Memory Region Classification & Preservation

| Descriptor Type | Code | Handling in PMM64 | Bare-Metal Safety Evaluation |
| :--- | :--- | :--- | :--- |
| `EfiConventionalMemory` | 7 | Marked **FREE** in bitmap | **SAFE**: Used for kernel frame allocations. |
| `EfiBootServicesCode` | 3 | Marked **FREE** after handoff | **SAFE**: UEFI Boot Services are dead after EBS; reclaimable. |
| `EfiBootServicesData` | 4 | Marked **FREE** after handoff | **SAFE**: Boot services data structures reclaimable. |
| `EfiRuntimeServicesCode` | 5 | Marked **USED / RESERVED** | **SAFE**: Preserved for firmware runtime operations. |
| `EfiRuntimeServicesData` | 6 | Marked **USED / RESERVED** | **SAFE**: Preserved for firmware runtime operations. |
| `EfiACPIReclaimMemory` | 9 | Marked **USED / RESERVED** | **CRITICAL**: Preserved so ACPI tables remain intact for `acpi64`. |
| `EfiACPIMemoryNVS` | 10 | Marked **USED / RESERVED** | **CRITICAL**: Preserved; contains ACPI non-volatile state. |
| `EfiMemoryMappedIO` | 11 | Marked **USED / RESERVED** | **SAFE**: Excluded from RAM frame allocation. |
| `EfiMemoryMappedIOPortSpace`| 12 | Marked **USED / RESERVED** | **SAFE**: Excluded from RAM frame allocation. |
| `EfiReservedMemoryType` | 0 | Marked **USED / RESERVED** | **SAFE**: Firmware-reserved blocks protected. |
| `EfiUnusableMemory` | 8 | Marked **USED / RESERVED** | **SAFE**: Defective memory regions skipped. |

### 2.2 PMM64 Frame Allocation Overlap Prevention
In addition to descriptors, `pmm64_init()` explicitly reserves seven critical system regions:
1. Low 1 MiB (`0x00000000..0x00100000`) - Real-mode vectors, BDA, and SMM trampolines.
2. Kernel image physical footprint (`0x01000000..kernel_end`).
3. Frame allocator bitmap storage.
4. `elsea_uefi_boot_info_t` buffer.
5. UEFI Memory Map descriptor array.
6. GOP linear framebuffer physical extent (`fb_base..fb_base + fb_size`).
7. Initrd archive physical extent (`initrd_phys_base..initrd_phys_base + initrd_size`).

---

## 3. Virtual Memory Manager (VMM64) Mapping Strategy

### 3.1 Existing Virtual Address Space Layout
- `0x0000000000000000..0x00000000FFFFFFFF` (0..4 GiB): Identity mapped using 2 MiB huge pages (`VMM_FLAG_WRITABLE | VMM_FLAG_HUGE`).
- `0x0000000080000000..` (GOP FB): Explicitly mapped with 4 KiB pages if above/overlapping identity space.
- `0xFFFFFFFF80000000..0xFFFFFFFFFFFFFFFF` (Kernel Higher Half): Maps physical `0..512 MiB` to higher half.
- `0xFFFFFFFF90000000..` (Kernel Heap): Dedicated virtual range for dynamic `heap64` allocations.
- `0x0000000000400000..` (Userspace ELF): Isolated per-process PML4 address spaces.

### 3.2 The >4 GiB MMIO Gap
On the Intel Core Ultra 7 255H with 16GB, 32GB, or 64GB RAM:
- High PCIe MMIO windows are placed by firmware between `0x400000000` (16 GiB) and `0x800000000` (32 GiB) or higher.
- If a PCIe driver attempts to read a 64-bit BAR directly via physical address, a Page Fault (`#PF`) will immediately occur because addresses $> 4 \text{ GiB}$ are unmapped.
- **Solution:** Implement a dedicated virtual MMIO mapping window:
  ```c
  void* vmm64_map_mmio(uint64_t phys_addr, size_t size_bytes, uint64_t flags);
  ```
  Mapped into a non-executable higher-half MMIO range (`0xFFFFFF8000000000..0xFFFFFF80FFFFFFFF`).

---

## 4. GOP Framebuffer Cache Policy Optimization (PAT)

### 4.1 Caching Comparison for Display Surfaces

```mermaid
flowchart LR
    UC["Uncacheable (UC)<br/>Every pixel read/write hits memory bus<br/>Extremely slow"] --> WT["Write-Through (WT) - Current<br/>Reads hit cache, writes flush immediately<br/>Moderate latency"]
    WT --> WC["Write-Combining (WC) - Target<br/>Writes coalesced into 64-byte burst buffers<br/>Optimal Framebuffer Throughput"]
```

### 4.2 Page Attribute Table (PAT) Configuration
The CPU Page Attribute Table MSR (`IA32_PAT` at MSR `0x277`) defines 8 memory types indexed by combinations of `PAT`, `PCD`, and `PWT` bits in the page table entry.
- Default PAT register: `0x0007040600070406` (PA0=WB, PA1=WT, PA2=UC-, PA3=UC, PA4=WB, PA5=WT, PA6=UC-, PA7=UC).
- Target PAT configuration: Program PA4 or PA2 as **Write-Combining (WC = 0x01)**:
  `wrmsr(0x277, 0x0007010600070106ULL)`.
- When mapping framebuffer pages in `vmm64_init()`, setting `(1 << 7)` (PAT bit in 4KB PTE) or `(1 << 12)` in PDE selects Write-Combining.
- **Result:** Drastically reduces CPU cache stalls during LVGL v8 compositor rendering at 1080p and higher resolutions.
