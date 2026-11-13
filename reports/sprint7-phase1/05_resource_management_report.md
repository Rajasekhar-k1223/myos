# ELSEA OS – Sprint 7 Phase 1: Engineering Report 05
# Resource Management & Arbitration Report

## 1. Resource Categorization

Resource allocation is managed in `src/arch/x86_64/devmgr/device_resource64.h`:

```c
typedef enum {
    RES_TYPE_NONE = 0,
    RES_TYPE_MMIO = 1,
    RES_TYPE_IRQ  = 2,
    RES_TYPE_DMA  = 3,
    RES_TYPE_BAR  = 4
} res_type_t;
```

Each resource structure tracks physical parameters, ownership by `owner_dev_id`, allocation flags, and sharing attributes.

### 1.1 Memory-Mapped I/O (MMIO)
Tracks device control registers and linear video memory:
- Physical base address (`phys_base`), byte length (`length`), and caching policy (Uncacheable, Write-Combining, Write-Back).
- Validated via bounds checking to prevent overlapping regions.

### 1.2 Interrupt Requests (IRQ)
Tracks interrupt delivery lines:
- Vector number (0..255), Global System Interrupt (GSI), trigger mode (0 = Edge, 1 = Level), and polarity (0 = Active-High, 1 = Active-Low).

### 1.3 Direct Memory Access (DMA)
Tracks contiguous physical memory buffers used for bus-mastering transactions:
- Buffer physical base address, allocated byte length, and host alignment constraints.

### 1.4 PCI Base Address Registers (BAR)
Tracks hardware BAR assignments decoded from PCI configuration space:
- BAR index (0..5), type (MMIO vs. I/O Port), 64-bit address capability, and prefetchability.

## 2. Collision Detection & Bounds Validation

### 2.1 Overlap Detection (`res_check_overlap`)
Whenever an MMIO or BAR resource is registered via `devmgr64_add_resource()`, the arbitrator checks every existing active resource in `s_resources[]`:
```c
static inline bool res_check_overlap(uint64_t b1, uint64_t l1, uint64_t b2, uint64_t l2) {
    if (l1 == 0 || l2 == 0) return false;
    uint64_t end1 = b1 + l1;
    uint64_t end2 = b2 + l2;
    return (b1 < end2 && end1 > b2);
}
```
If an address overlap is detected between two devices (and the resource is not explicitly flagged `is_sharable`), registration is rejected with `-EBUSY` (-16).

### 2.2 Integer Arithmetic Overflow Prevention
Before checking overlap, `devmgr64_add_resource()` validates that `phys_base + length >= phys_base`. Any wrapped or 64-bit truncated ranges (such as base `0xFFFFFFFFFFFFF000` + length `0x8000`) are immediately rejected with `-EINVAL` (-22).

### 2.3 Double-Release Protection
`devmgr64_release_resource()` validates that the target resource exists and is currently in use. Attempting to release a previously released resource returns `-EBUSY` (-16) and logs a kernel security alert.

## 3. Absence of Hardware IOMMU / VT-d Isolation

ELSEA OS explicitly documents that in the current architecture:
- Memory resource tracking is enforced purely through **kernel software accounting**.
- There is currently no active **hardware IOMMU / Intel VT-d / AMD-Vi** page-table remapping.
- As a consequence, physical DMA bus-master devices retain hardware capability to address all physical memory. Peripheral drivers must remain trusted kernel-level entities.
