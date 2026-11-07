# ELSEA OS Sprint 5 Phase 4: DMA Allocator Architecture

## 1. Overview and Purpose

Direct Memory Access (DMA) enables high-speed peripheral controllers—such as Universal Serial Bus (USB) xHCI host controllers, Non-Volatile Memory Express (NVMe) solid-state storage, and Serial ATA (SATA) AHCI controllers—to perform direct memory transfers to and from physical RAM without CPU mediation.

In the native x86-64 long-mode kernel of ELSEA OS, physical memory management is governed by the Physical Memory Manager (`pmm64`), which operates on 4096-byte page frames. However, hardware DMA engines impose strict architectural constraints beyond basic single-frame allocations:
1. **Contiguity**: Multi-page data buffers, ring segments, and context arrays require physically contiguous page allocations.
2. **Alignment**: Hardware data structures frequently require alignments substantially larger than 4 KiB (for example, the Device Context Base Address Array requires 64-byte alignment; Event Ring Segment Tables require 64-byte alignment; Command and Event Rings require 64-byte to 4 KiB alignment; and certain buffers require 64 KiB alignment).
3. **Physical Address Bounds**: While xHCI supports 64-bit DMA addressing (`AC64 = 1` in `HCCPARAMS1`), legacy PCI controllers or specific DMA controllers may be restricted to 32-bit physical addresses (`max_phys <= 0xFFFFFFFF`).
4. **Cleanliness**: Hardware controllers read context and command rings immediately upon activation; DMA allocations must be strictly zero-initialized to avoid interpreting residual memory noise as active transfer descriptors or invalid pointers.
5. **Tracking & Diagnostics**: Dynamic allocation of DMA resources must be tracked to detect memory leaks, verify deallocations, and report detailed statistics.

To address these requirements, ELSEA OS introduces the native 64-bit DMA Allocator subsystem (`src/arch/x86_64/memory/dma64.h` and `dma64.c`), integrated directly with `pmm64` and `vmm64`.

---

## 2. PMM64 Contiguous and Aligned Allocation Engine

The foundation of the DMA allocator is the contiguous and aligned physical frame allocation function added to `pmm64`:

```c
uint64_t pmm64_alloc_frames_aligned(size_t count, uint64_t alignment, uint64_t max_phys);
```

### Algorithm Implementation:
1. **Parameter Normalization**: If `alignment` is smaller than `PAGE_SIZE` (4096), it is normalized to `PAGE_SIZE`. The alignment step in frames is calculated as:
   $$\text{align\_frames} = \frac{\text{alignment}}{\text{PAGE\_SIZE}}$$
2. **Upper Boundary Clamping**: If `max_phys` is specified (non-zero), the maximum searchable frame index is clamped:
   $$\text{max\_frame} = \min\left(\text{pmm64\_total\_frames}, \frac{\text{max\_phys} + 1}{\text{PAGE\_SIZE}}\right)$$
3. **Aligned Scanning**:
   - The frame pointer `f` begins at frame index 1 (avoiding the null frame at `0x00000000`) and advances by `align_frames` at each step.
   - For each candidate starting frame `f`, the bitmap is queried for `count` consecutive frames:
     $$\forall i \in [0, \text{count}-1]: \text{bitmap\_test}(f + i) == 0$$
   - If any frame $f + i$ is already allocated, the search advances to the next aligned frame boundary:
     $$f \leftarrow ((f + i + \text{align\_frames}) / \text{align\_frames}) \times \text{align\_frames}$$
   - When `count` contiguous free frames are found within `max_frame`, all `count` bits are atomically marked as used in the bitmap, and `pmm64_used_frames` is incremented by `count`.
   - The returned physical address is:
     $$\text{phys\_addr} = f \times \text{PAGE\_SIZE}$$

---

## 3. DMA Allocator Interface and Buffer Descriptor Architecture

The DMA allocator provides a high-level API operating on structured buffer descriptors (`dma_buffer_t`):

```c
typedef struct {
    uint64_t phys_addr;  /* Contiguous physical base address (for hardware registers) */
    void*    virt_addr;  /* Kernel virtual address for CPU read/write access */
    size_t   size;       /* Buffer size in bytes (rounded up to page multiple) */
    size_t   page_count; /* Number of contiguous physical 4096-byte frames */
    uint64_t alignment;  /* Alignment constraint requested at allocation time */
    uint32_t flags;      /* Operational flags (e.g. DMA_FLAG_ZERO, DMA_FLAG_LOW32) */
    uint8_t  active;     /* Allocation status marker (1 = allocated, 0 = freed) */
} dma_buffer_t;
```

### Core Operations:

1. **`dma64_init()`**:
   Initializes the DMA tracking table (`DMA_MAX_BUFFERS = 128`), zeroes active statistics, and verifies integration with PMM64 and VMM64.
2. **`dma64_alloc(size_t size, uint64_t alignment, uint32_t flags, dma_buffer_t* out_buf)`**:
   - Validates that `size > 0` and `out_buf != NULL`.
   - Calculates page count:
     $$\text{pages} = \frac{\text{size} + \text{PAGE\_SIZE} - 1}{\text{PAGE\_SIZE}}$$
   - Enforces default alignment of 4096 bytes if `alignment == 0`.
   - Determines `max_phys` boundary: if `flags & DMA_FLAG_LOW32`, `max_phys = 0xFFFFFFFF`; otherwise `0` (unrestricted 64-bit physical memory).
   - Invokes `pmm64_alloc_frames_aligned(pages, alignment, max_phys)`.
   - Derives kernel virtual address via higher-half direct mapping:
     $$\text{virt\_addr} = \text{phys\_addr}$$
     (In the current long-mode identity/direct-mapped kernel space, physical memory is accessible directly at 1:1 identity or higher-half mapping).
   - If `flags & DMA_FLAG_ZERO`, executes `memset(virt_addr, 0, pages * PAGE_SIZE)`.
   - Registers the allocation in the internal tracking table and updates aggregate statistics: `total_allocations`, `active_allocations`, and `total_bytes_allocated`.
3. **`dma64_free(dma_buffer_t* buf)`**:
   - Validates buffer state (`buf->active == 1`).
   - Releases the physical frames to PMM64 via `pmm64_free_frames(buf->phys_addr, buf->page_count)`.
   - Zeroes the memory region to prevent lingering sensitive data or dangling descriptor accesses.
   - Updates tracking table, decrements `active_allocations`, and clears `buf->active`.
4. **`dma64_get_stats(dma_stats_t* out_stats)`**:
   Returns snapshot of current memory allocations, lifetime allocation counts, active allocations, and memory utilization.

---

## 4. Verification and Self-Test Suite

The DMA subsystem includes an integrated verification test suite executed at kernel initialization (`dma64_test()`):

- **Test 1 (Standard 4 KiB Contiguous Allocation)**: Allocates 2 pages (8 KiB) with 4 KiB alignment. Verifies physical address validity and zero-filling.
- **Test 2 (64 KiB Aligned Allocation)**: Allocates 4 pages (16 KiB) with a strict 64 KiB ($0x10000$) alignment requirement. Verifies `(phys_addr & 0xFFFF) == 0`.
- **Test 3 (Boundary Rejection)**: Submits invalid allocation requests (size 0, NULL descriptor pointer). Confirms clean error code returns without system faults.
- **Test 4 (Zero Initialization Integrity)**: Scans every byte of an allocated 4096-byte buffer, asserting that all values are zero.
- **Test 5 (Release and Leak Check)**: Frees all allocated test buffers. Queries `dma64_get_stats()` to ensure `active_allocations == 0` and `active_bytes == 0`.

All 5 self-tests pass unconditionally on boot.
