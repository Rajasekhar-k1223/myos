# ELSEA OS — Sprint 6 Phase 2: Report 07
# DMA Safety, Memory Boundaries & Buffer Lifecycle

## 1. Executive Summary

Networking subsystems process asynchronous input arriving from external hardware. In x86-64 long mode, improper packet buffer management risks use-after-free, double recycling, buffer overrun, and memory corruption.

This report evaluates the memory boundaries, synchronization rules, and buffer lifecycle established for Sprint 6 Phase 2.

---

## 2. Packet Buffer Lifecycle & Ownership

Packet buffers operate via the static 128-entry DMA buffer pool (`net_buf_t`):

```
                   [net_buf_alloc()]
                          │
                          ▼
                  [STATE_ALLOCATED]
                          │
         ┌────────────────┴────────────────┐
         │                                 │
   (TX Path)                         (RX Path)
         ▼                                 ▼
[STATE_DEVICE_OWNED]               [STATE_RX_READY]
         │ (e1000 DMA Read)                │ (e1000 DMA Write)
         ▼                                 ▼
   [DD status bit]                  [e1000_poll_rx]
         │                                 │
         └────────────────┬────────────────┘
                          ▼
                   [net_buf_free()]
                          │
                          ▼
                    [STATE_FREE]
```

### 2.1 Rules Enforced:
1. **Zero Heap Allocation in Fast Path**:
   Neither Ethernet packet transmission nor ARP reception allocates dynamic memory from `kmalloc64()`. All buffers reside in the preallocated 256 KiB static pool below 4 GiB (`dma64_alloc_page`).
2. **Buffer Recycling Integrity**:
   Buffers are owned strictly by either the hardware NIC ring or the software protocol engine. When `e1000_poll_rx()` retrieves a completed descriptor, it immediately swaps in a fresh buffer from the free pool. If the free pool were ever exhausted, the packet is dropped at the ring level rather than corrupting memory.
3. **Double Free Protection**:
   `net_buf_free()` validates that the buffer state is not already `NET_BUF_STATE_FREE` before restoring it to the pool under `s_pool_lock`.

---

## 3. Memory Barriers & Cache Coherency

x86-64 CPUs feature out-of-order execution pipelines and store buffers. To guarantee that packet data copied by the CPU is completely flushed to physical RAM before the NIC controller attempts DMA reads:

```c
static inline void net_buf_sync_to_device(net_buf_t* buf) {
    (void)buf;
    __asm__ volatile ("mfence" ::: "memory");
}
```
Similarly, when polling received packets:
```c
static inline void net_buf_sync_from_device(net_buf_t* buf) {
    (void)buf;
    __asm__ volatile ("mfence" ::: "memory");
}
```
These hardware memory barriers prevent the CPU from reading stale cache lines before the NIC's DMA write completes.

---

## 4. Lock Ordering Hierarchy

To eliminate deadlocks between interrupts, timer ticks, and background threads, ELSEA OS strictly enforces a unidirectional lock acquisition hierarchy:

```
1. Local CPU Interrupt Disable (cli via irqsave)
   └── 2. s_e1000_lock (Driver Register & Ring Lock)
        └── 3. s_eth_lock (Ethernet Layer Telemetry Lock)
             └── 4. s_arp_lock (ARP Protocol Engine & Cache Lock)
                  └── 5. s_netif_lock (Interface Table Lock)
                       └── 6. s_pool_lock (DMA Packet Buffer Pool Lock)
```
Locks are never acquired in reverse order. When an incoming packet is dispatched to higher layers, `e1000_poll_rx()` releases `s_e1000_lock` prior to invoking the callback, preventing recursive deadlocks if the callback sends an immediate reply.
