# ELSEA OS — Sprint 6 Phase 2: Report 09
# Network Security, Robustness & Malicious Frame Defense

## 1. Executive Summary

Because Address Resolution Protocol operates in an unauthenticated broadcast domain, it is vulnerable to malicious inputs such as frame truncation, buffer overflows, cache poisoning, spoofing, and resource exhaustion.

Sprint 6 Phase 2 incorporates defensive verification gates across the Ethernet Layer 2 and ARP protocol engine to neutralize these threats.

---

## 2. Security Threat Matrix & Defensive Gates

| Threat / Attack Vector | Vulnerability Description | Defensive Countermeasure in ELSEA OS | Verification Test |
| :--- | :--- | :--- | :--- |
| **Ethernet Truncation** | Frame < 14 bytes causes out-of-bounds header read | Checked in `ethernet64_receive`: `len < ETH_HLEN` drops frame and increments `rx_malformed` | `TEST-P2-13` (PASS) |
| **Oversized Ethernet Frame** | Frame > 1518 bytes overflows kernel buffer | Enforced MTU limit: `len > ETH_MAX_FRAME_LEN` drops frame | `TEST-P2-13` (PASS) |
| **Zero Destination MAC** | Transmitting to `00:00:00:00:00:00` causes switch misbehavior | `ethernet64_send` explicitly validates against all-zero MAC | `TEST-P2-13` (PASS) |
| **Foreign Unicast Flood** | Processing packets addressed to other nodes wastes CPU | MAC destination filter drops non-local, non-broadcast unicasts | `TEST-P2-04` (PASS) |
| **ARP Truncation** | ARP payload < 28 bytes causes memory read fault | Checked in `arp64_receive`: `len < sizeof(arp_packet_t)` drops packet | `TEST-P2-14` (PASS) |
| **Invalid Hardware / Protocol** | Corrupted `htype` or `ptype` misidentifies address lengths | Validates `htype == 1`, `ptype == 0x0800`, `hlen == 6`, `plen == 4` | `TEST-P2-14` (PASS) |
| **Broadcast Sender MAC Poisoning**| Attacker advertises broadcast MAC `FF:..:FF` to hijack traffic | `arp64_receive` rejects `sha` if broadcast, zero, or multicast | `TEST-P2-14` (PASS) |
| **Invalid Sender IP Poisoning** | Attacker claims `0.0.0.0` or `255.255.255.255` | `arp64_receive` rejects `spa == 0.0.0.0` or `255.255.255.255` | `TEST-P2-14` (PASS) |
| **Cache Exhaustion DoS** | Flooding unique random IPs exhausts kernel heap | Bounded static cache (32 slots); LRU eviction when table is full | `TEST-P2-08` (PASS) |
| **Pending Resolution Hang** | Lost ARP reply causes thread/subsystem to block indefinitely | Bounded timeout (2s) and max retries (3); transitions to EXPIRED | `TEST-P2-16` (PASS) |

---

## 3. Detailed Inspection of Poisoning Defense

In `src/arch/x86_64/net/arp64.c`:

```c
/* Security check: Reject invalid Sender Hardware Address (SHA) */
if (memcmp(pkt->sha, BCAST_MAC, 6) == 0 ||
    memcmp(pkt->sha, ZERO_MAC, 6) == 0 ||
    (pkt->sha[0] & 0x01) != 0) { /* Multicast bit */
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    s_arp_stats.poison_attempts_dropped++;
    spinlock64_release_irqrestore(&s_arp_lock, flags);
    serial64_print("[ARP64] Security Alert: Dropped ARP packet with invalid sender MAC\n");
    return -1;
}

/* Security check: Reject invalid Sender Protocol Address (SPA) */
static const uint8_t ZERO_IP[4]  = {0, 0, 0, 0};
static const uint8_t BCAST_IP[4] = {255, 255, 255, 255};
if (memcmp(pkt->spa, ZERO_IP, 4) == 0 || memcmp(pkt->spa, BCAST_IP, 4) == 0) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    s_arp_stats.poison_attempts_dropped++;
    spinlock64_release_irqrestore(&s_arp_lock, flags);
    serial64_print("[ARP64] Security Alert: Dropped ARP packet with invalid sender IP\n");
    return -1;
}
```

---

## 4. Known Protocol Limitations (RFC 826 Scope)

ARP is fundamentally an unauthenticated broadcast protocol. While ELSEA OS enforces syntactic validation, broadcast/multicast rejection, and LRU bounded caching, **it cannot prevent a rogue host on the same local L2 segment from claiming an IP address that belongs to another legitimate node**. Cryptographic protection against ARP spoofing requires 802.1X port authentication or static ARP entries, which are tracked as future operational security features.
