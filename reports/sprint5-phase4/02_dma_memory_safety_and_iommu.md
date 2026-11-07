# ELSEA OS Sprint 5 Phase 4: DMA Memory Safety and IOMMU Architecture

## 1. DMA Safety Paradigm in ELSEA OS

Direct Memory Access (DMA) bypasses standard CPU paging translation when peripheral devices issue memory transactions directly on the PCIe fabric. This introduces distinct security and memory-integrity challenges:
- **Rogue DMA / DMA Attacks**: A malicious or errant PCIe peripheral could overwrite kernel code, page tables, or userspace memory spaces if physical addresses are unconstrained.
- **Cache Coherency Conflicts**: x86-64 processors enforce snooped cache coherence for PCIe bus masters, meaning the CPU cache and physical memory maintain coherence for standard DMA buffers. However, MMIO control registers must strictly avoid caching to prevent stale reads and delayed writes.
- **Buffer Overruns**: Peripheral controllers writing past the designated transfer buffer boundaries could corrupt adjacent kernel memory structures.

ELSEA OS addresses these risks through strict memory design policies, memory tagging, uncached MMIO mappings, and an architecture ready for Intel VT-d / AMD-Vi IOMMU translation.

---

## 2. Memory Attribute Separation: MMIO vs DMA Buffers

ELSEA OS enforces a strict architectural boundary between **MMIO Register Spaces** and **DMA Memory Buffers**:

| Property | MMIO Register Space | DMA Memory Buffers |
| :--- | :--- | :--- |
| **Target** | Device Controller Registers (BARs) | Host Physical RAM (Rings, Contexts, TRBs) |
| **Direction** | CPU reads/writes device internal registers | Device reads/writes host RAM via PCIe bus mastering |
| **VMM Mapping** | Uncacheable (`PAT / PCD / PWT` flags set) | Normal Write-Back (snooped by CPU hardware) |
| **Access Granularity** | Strict 32-bit or 64-bit aligned MMIO access | Byte, word, dword, or 16-byte TRB burst transfers |
| **Allocation Mechanism** | `vmm64_map_mmio()` at virtual `0xFFFFFF8000000000+` | `dma64_alloc()` backed by `pmm64` contiguous frames |

### Memory Barrier Requirements
Because modern out-of-order x86-64 CPU cores can reorder memory writes, the xHCI driver enforces explicit hardware barriers:
- When writing Transfer Request Blocks (TRBs) to command or transfer rings, software updates the `Cycle Bit` last, followed by an `__asm__ volatile("mfence" ::: "memory")` barrier before ringing the doorbell register.
- This ensures the xHCI DMA controller will never observe a partially-written TRB with an active cycle bit.

---

## 3. Buffer Isolation and Zeroing

1. **Mandatory Pre-Clear**:
   Hardware controllers (especially xHCI) treat non-zero fields in context structures as configuration flags or physical pointers. The DMA allocator guarantees 100% zero-initialization on allocation via `DMA_FLAG_ZERO`.
2. **Post-Clear on Free**:
   When `dma64_free()` is executed, the entire buffer range is zeroed prior to returning the frames to the physical allocator. This prevents information leakage between processes and eliminates dangling descriptor hazards.
3. **Tracking & Leak Auditing**:
   Every allocation registers the calling subsystem, physical frame base, page count, and active status in a protected kernel array. At any time, `dma64_get_stats()` validates that no buffers are orphaned.

---

## 4. IOMMU (Intel VT-d / AMD-Vi) Readiness

On bare-metal modern platforms (such as the Intel Core Ultra 7 255H / Arrow Lake-H target), physical memory is protected by the Intel VT-d (Virtualization Technology for Directed I/O) hardware unit:
- In Sprint 5 Phase 2, the ACPI discovery engine identified the DMAR (DMA Remapping Reporting) table signature in the XSDT.
- The DMA allocator API (`dma_buffer_t`) cleanly separates `phys_addr` (the bus address passed to the hardware) from `virt_addr` (the kernel pointer used by software).
- When the Intel VT-d driver is enabled in future sprints, the DMA allocator will program the DMAR page tables, mapping IOVA (I/O Virtual Address) to the underlying physical frame and returning the IOVA as `phys_addr`. No changes to driver code (such as `xhci64.c`) will be required, maintaining complete interface transparency.
