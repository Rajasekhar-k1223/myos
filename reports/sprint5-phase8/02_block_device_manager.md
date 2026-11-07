# ELSEA OS Sprint 5 Phase 8: Common Block Device Abstraction

## 1. Overview
The block device abstraction layer (`src/shared/block/block_device.h` & `block_device.c`) provides a uniform interface for disparate physical storage backends (PCIe NVMe, PCI AHCI SATA, and Primary IDE ATA).

## 2. Block Device Structure & Operations
```c
struct block_device {
    uint32_t                id;
    char                    name[16];
    char                    model[40];
    char                    serial[24];
    block_dev_type_t        type;
    block_device_state_t    state;
    uint64_t                sector_count;
    uint32_t                sector_size;
    bool                    is_online;
    bool                    read_only;
    uint32_t                error_count;
    int                     last_error;
    const block_device_ops_t* ops;
    void*                   driver_data;
};
```

## 3. Operational Guarantees
1. **Dynamic Capacity**: Handles 64-bit LBA sector counts and sizes up to 16 EiB without overflow.
2. **Overflow-Safe Bounds Checking**: Arithmetic boundary checks:
   `if (lba + count < lba || lba + count > dev->sector_count) return BLOCK_ERR_BOUNDS (-2);`
3. **Common Read-Only Gate**: Write calls intercepted at block level returning `BLOCK_ERR_READONLY (-5)`.
4. **Error Tracking & State Transitions**: Tracks error counts per device and transitions to `BLOCK_STATE_DEGRADED` or `BLOCK_STATE_FAILED` upon repeated errors.
5. **Safe Device Removal**: `block_unregister_device()` marks devices `BLOCK_STATE_REMOVED`, zeroing references to prevent dangling handles or use-after-free bugs.
