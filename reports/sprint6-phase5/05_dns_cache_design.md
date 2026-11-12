# Sprint 6 Phase 5: Bounded DNS Cache Design & Invalidation

## 1. Cache Data Structure & Sizing

The DNS cache in ELSEA OS is statically allocated to maintain deterministic kernel memory usage:

```c
#define DNS_CACHE_MAX 32

typedef struct {
    char        domain[DNS_MAX_NAME_LEN];
    uint8_t     ip_addr[4];
    uint32_t    ttl_sec;
    uint64_t    created_tick;
    uint64_t    expire_tick;
    uint32_t    access_count;
    bool        is_negative;
    bool        in_use;
} dns_cache_entry_t;
```

Total memory footprint: `32 entries * ~160 bytes ≈ 5.1 KB`, residing in the kernel BSS segment.

## 2. Replacement Policy & Synchronization

1. **Least-Recently Used (LRU) Eviction**:
   - Each access increments a global monotonic access counter `s_cache_access_counter`.
   - When all 32 slots are occupied, the slot with the lowest `access_count` is selected as the eviction victim.
   - Eviction statistics are tracked via `s_dns_stats.cache_evictions`.

2. **Synchronization**:
   - Protected by `spinlock64_t s_dns_lock`.
   - Split locking (`dns_cache_insert_locked` vs `dns_cache_insert`) prevents recursive deadlock when the packet receiver callback inserts records while holding the subsystem lock.

## 3. TTL Enforcement & Negative Result Caching

1. **TTL Clamping**:
   - `TTL_MIN`: 5 seconds (prevents rapid cache cycling).
   - `TTL_MAX`: 86,400 seconds (24 hours, avoids excessively stale records).
   - Expiration ticks: `expire_tick = now_ticks + (ttl_sec * 100)`.

2. **Negative Result Caching**:
   - If an authoritative `NXDOMAIN` (RCODE 3) is received, an entry is inserted with `is_negative = true` and a bounded TTL of 60 seconds.
   - Subsequent queries within 60 seconds return immediate non-existence without generating redundant network traffic.

3. **Cache Invalidation & Inspection**:
   - `dns_cache_flush()` / `nslookup --flush`: Atomically clears all 32 cache slots.
   - `dns_cache_print()` / `nslookup --cache`: Emits a formatted console table showing domain, IP, remaining TTL, and hit statistics.
