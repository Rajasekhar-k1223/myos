# ELSEA OS — Sprint 6 Phase 2: Report 05
# Bounded ARP Cache Architecture & Expiration Policy

## 1. Executive Summary

To prevent unbounded dynamic memory allocation and safeguard kernel memory from memory exhaustion attacks, Sprint 6 Phase 2 introduces a bounded static ARP cache (`s_arp_cache`) with fine-grained expiration and LRU replacement policies.

---

## 2. Table Architecture & Memory Geometry

The cache is defined in `src/arch/x86_64/net/arp64.h`:

```c
#define ARP_CACHE_CAPACITY        32
#define ARP_DEFAULT_TTL_TICKS     30000 /* 300 seconds at 100 Hz */
#define ARP_PENDING_TIMEOUT_TICKS 200   /* 2 seconds */
#define ARP_MAX_RETRIES           3

typedef enum {
    ARP_STATE_FREE = 0,
    ARP_STATE_PENDING,
    ARP_STATE_RESOLVED,
    ARP_STATE_EXPIRED
} arp_entry_state_t;

typedef struct {
    uint8_t           ip[4];
    uint8_t           mac[6];
    arp_entry_state_t state;
    bool              has_ttl;
    uint32_t          retries;
    uint64_t          created_tick;
    uint64_t          last_used_tick;
    uint64_t          expire_tick;
} arp_cache_entry_t;
```

### 2.1 Storage Footprint
- 32 entries × 40 bytes = 1280 bytes.
- Statically allocated in kernel BSS (zero heap usage).
- Guarded by atomic spinlock `s_arp_lock`.

---

## 3. Cache Lifecycle & State Machine

```
               [FREE]
                 │
      ┌──────────┴──────────┐
      │ Send Request        │ Receive Reply / Gratuitous
      ▼                     ▼
  [PENDING]            [RESOLVED]
      │                     │
      │ Timeout / Retries   │ TTL Expired (300s)
      ▼                     ▼
  [EXPIRED] <───────────────┘
      │
      ▼
 (Reused / Evicted)
```

### 3.1 Duplicate Entry Handling
When an ARP announcement or reply is received for an IP already present in the cache:
- The existing slot is reused.
- The MAC address is updated.
- `last_used_tick` and `expire_tick` are refreshed.
- `s_arp_stats.entries_updated` is incremented.
- Verified by **`TEST-P2-15`**: duplicate update updated MAC without creating duplicate table entries.

### 3.2 Replacement Policy
When inserting a new IP address into a full table:
1. Search for any entry in `ARP_STATE_EXPIRED` or `ARP_STATE_FREE`.
2. If none, perform an LRU eviction search: locate the `ARP_STATE_RESOLVED` entry with the oldest `last_used_tick`.
3. Evict the LRU entry, record `entries_evicted++`, and reuse the slot.

---

## 4. Periodic Cache Cleanup & Expiration

The APIC timer scheduler tick (`scheduler64_tick()`) invokes `arp64_periodic()` once per second (every 100 ticks at 100 Hz):
- Scans active entries against `scheduler64_get_ticks()`.
- Transitions expired resolved entries (`now >= expire_tick`) to `ARP_STATE_EXPIRED`.
- Increments retry counts on pending entries. If retries exceed `ARP_MAX_RETRIES` (3), marks entry as `ARP_STATE_EXPIRED`.

---

## 5. Telemetry & Display Banner

The ARP cache exposes its runtime table via `arp64_print_cache()`:

```text
[ARP64] ARP Cache Table:
  Idx  IP Address       MAC Address        State     TTL (s)
  ---------------------------------------------------------
  [00] 192.168.1.100    00:50:56:c0:00:09  RESOLVED  10
  [01] 10.0.2.2         52:55:0a:00:02:02  RESOLVED  299
  [02] 10.0.2.99        52:54:00:12:34:aa  RESOLVED  300
  [03] 10.0.2.200       00:00:00:00:00:00  EXPIRED   0
```
