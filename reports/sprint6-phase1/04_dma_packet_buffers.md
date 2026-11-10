# ELSEA OS — Sprint 6 Phase 1: Report 04
# DMA Packet Buffer Architecture (`net_buf_t`)

## 1. Executive Summary

Network controllers operate asynchronously via Direct Memory Access (DMA) to transfer Ethernet frames to and from system RAM. In x86-64 long mode, legacy Ethernet controllers such as the Intel 82540EM (e1000) rely on 32-bit physical address descriptors.

Sprint 6 Phase 1 implements a dedicated static packet buffer pool (`net_buf_t`) utilizing preallocated contiguous DMA buffers mapped below the 4 GiB physical threshold, eliminating dynamic allocation latency during packet RX/TX.

---

## 2. Buffer Structure & Pool Design

Defined in:
- Header: `src/arch/x86_64/net/net_buf.h`
- Implementation: `src/arch/x86_64/net/net_buf.c`

### 2.1 Struct Definition

```c
typedef struct net_buf {
    uint8_t *data;              /* Pointer to buffer payload */
    uint32_t len;               /* Current payload length in bytes */
    uint32_t capacity;          /* Maximum capacity (2048 bytes) */
    uint32_t flags;             /* State flags (ALLOCATED, TX, RX) */
    uint64_t phys_addr;         /* Physical address for hardware DMA */
    struct net_device *dev;     /* Associated network device */
    uint32_t ref_count;         /* Reference count for sharing */
    uint32_t id;                /* Buffer pool index */
} net_buf_t;
```

### 2.2 Pool Parameters & Memory Geometry

- **Total Capacity**: 128 buffers (`NET_BUF_POOL_CAPACITY = 128`).
- **Buffer Size**: 2048 bytes per packet (`NET_BUF_DATA_SIZE = 2048`).
  - Supports standard MTU 1500 frames (1518 bytes including 14-byte Ethernet header and 4-byte CRC) plus alignment headroom.
- **Physical Allocation**:
  - Allocated at boot via `dma64_alloc_page()` in low memory (< 4 GiB).
  - Total contiguous DMA buffer memory: 128 × 2048 = 256 KiB (64 pages).
- **Control Metadata**:
  - `net_buf_pool[128]` stored in kernel data section.
  - Guarded by `spinlock64_t pool_lock`.

---

## 3. Physical Address Mapping & Reverse Lookup

Legacy NIC descriptors store only the 32-bit physical address `phys_addr`. When processing received descriptors or completed TX descriptors, the driver must quickly resolve the matching kernel `net_buf_t` without iterating through memory lists.

### Fast Reverse Lookup Implementation:
Because all 128 buffers reside in a single contiguous physical DMA allocation:
```c
net_buf_t *net_buf_from_phys(uint64_t phys_addr) {
    if (phys_addr < pool_phys_base || phys_addr >= pool_phys_base + pool_total_size) {
        return NULL;
    }
    uint32_t idx = (uint32_t)((phys_addr - pool_phys_base) / NET_BUF_DATA_SIZE);
    if (idx < NET_BUF_POOL_CAPACITY) {
        return &net_buf_pool[idx];
    }
    return NULL;
}
```
This resolution operates in $O(1)$ constant time with zero branch misprediction penalty.

---

## 4. Cache Coherency & Memory Barriers

On x86-64 processors, DMA is generally cache-coherent via hardware bus snooping. However, instruction reordering and CPU store buffers can expose descriptor ring updates before packet payload writes complete.

`net_buf_sync_for_device()` and `net_buf_sync_for_cpu()` enforce memory ordering using hardware fence instructions:
```c
void net_buf_sync_for_device(net_buf_t *buf) {
    /* Ensure all CPU stores to payload complete before hardware DMA starts */
    __asm__ volatile("mfence" ::: "memory");
}

void net_buf_sync_for_cpu(net_buf_t *buf) {
    /* Ensure hardware writes are visible to CPU before reading */
    __asm__ volatile("lfence" ::: "memory");
}
```

---

## 5. Verification & Test Evidence

Validated through `net_buf_test()` during boot:

| Test ID | Objective | Expected | Result |
| :--- | :--- | :--- | :--- |
| **TEST-NET-08** | DMA Physical Bounds | Buffers allocated strictly below 4 GiB | **PASS** |
| **TEST-NET-09** | Physical Reverse Lookup | Physical address resolves to correct buffer index | **PASS** |
| **TEST-NET-10** | Memory Barrier Primitives | `mfence` and `lfence` execute cleanly | **PASS** |
| **TEST-NET-11** | Pool Recycling & Leaks | Allocating and freeing buffers preserves 100% pool capacity | **PASS** |

### Console Verification Evidence:
```text
[NET_BUF] Initialized DMA packet buffer pool (128 buffers, 256 KB)
[NET_BUF] DMA memory: virt=0xffff800000000000, phys=0x0000000007d40000 - 0x0000000007d80000
[NET_BUF] Running net_buf validation test...
[NET_BUF] Test 1: Allocate & physical bounds: OK (phys=0x7d40000)
[NET_BUF] Test 2: Reverse physical lookup: OK
[NET_BUF] Test 3: Sync & memory barriers: OK
[NET_BUF] Test 4: Pool recycling & leak check: OK (free=128)
[NET_BUF] Test passed.
```

---

## 6. Sizing Justification

The Intel 82540EM driver commits:
- 32 descriptors to the Receive Ring (32 buffers).
- 32 descriptors to the Transmit Ring (32 buffers).
Total committed to hardware: **64 buffers**.

With a pool capacity of 128 buffers:
- 64 buffers remain available for ingress pipeline processing, deferred work queuing, and upper layer transmission queues.
- This prevents pool exhaustion during sustained network traffic.
