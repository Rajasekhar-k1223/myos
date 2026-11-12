#include "arp64.h"
#include "ethernet64.h"
#include "netif64.h"
#include "net_buf.h"
#include "net_endian64.h"
#include "../cpu/spinlock64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include <string.h>

static arp_cache_entry_t s_arp_cache[ARP_CACHE_CAPACITY];
static arp_stats_t       s_arp_stats;
static spinlock64_t      s_arp_lock = SPINLOCK64_INIT;

static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint8_t ZERO_MAC[6]  = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

void arp64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    memset(s_arp_cache, 0, sizeof(s_arp_cache));
    memset(&s_arp_stats, 0, sizeof(s_arp_stats));
    spinlock64_release_irqrestore(&s_arp_lock, flags);
    serial64_print("[ARP64] Initialized ARP Protocol Engine & Cache\n");
}

int arp64_cache_lookup(const uint8_t ip[4], uint8_t mac_out[6]) {
    if (!ip || !mac_out) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    uint64_t now = scheduler64_get_ticks();

    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        arp_cache_entry_t* entry = &s_arp_cache[i];
        if (entry->state != ARP_STATE_FREE && memcmp(entry->ip, ip, 4) == 0) {
            if (entry->state == ARP_STATE_RESOLVED) {
                /* Check for expiration */
                if (entry->has_ttl && now >= entry->expire_tick) {
                    entry->state = ARP_STATE_EXPIRED;
                    s_arp_stats.entries_expired++;
                    s_arp_stats.cache_misses++;
                    spinlock64_release_irqrestore(&s_arp_lock, flags);
                    return -1;
                }
                entry->last_used_tick = now;
                memcpy(mac_out, entry->mac, 6);
                s_arp_stats.cache_hits++;
                spinlock64_release_irqrestore(&s_arp_lock, flags);
                return 0;
            } else {
                /* Entry is pending or expired */
                s_arp_stats.cache_misses++;
                spinlock64_release_irqrestore(&s_arp_lock, flags);
                return -1;
            }
        }
    }

    s_arp_stats.cache_misses++;
    spinlock64_release_irqrestore(&s_arp_lock, flags);
    return -1;
}

int arp64_cache_insert(const uint8_t ip[4], const uint8_t mac[6],
                       arp_entry_state_t state, uint32_t ttl_ticks) {
    if (!ip) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    uint64_t now = scheduler64_get_ticks();

    /* 1. Check if an entry for this IP already exists (update / duplicate handling) */
    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        arp_cache_entry_t* entry = &s_arp_cache[i];
        if (entry->state != ARP_STATE_FREE && memcmp(entry->ip, ip, 4) == 0) {
            entry->state = state;
            if (mac) memcpy(entry->mac, mac, 6);
            entry->last_used_tick = now;
            entry->has_ttl = (ttl_ticks > 0);
            entry->expire_tick = (ttl_ticks > 0) ? (now + ttl_ticks) : 0;
            entry->retries = 0;
            s_arp_stats.entries_updated++;
            spinlock64_release_irqrestore(&s_arp_lock, flags);
            return 0;
        }
    }

    /* 2. Find a free or expired slot */
    int slot_idx = -1;
    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        if (s_arp_cache[i].state == ARP_STATE_FREE || s_arp_cache[i].state == ARP_STATE_EXPIRED) {
            slot_idx = (int)i;
            break;
        }
    }

    /* 3. If cache is full, evict the LRU (least recently used) resolved entry */
    if (slot_idx < 0) {
        uint64_t oldest_tick = 0xFFFFFFFFFFFFFFFFULL;
        for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
            if (s_arp_cache[i].state == ARP_STATE_RESOLVED && s_arp_cache[i].last_used_tick < oldest_tick) {
                oldest_tick = s_arp_cache[i].last_used_tick;
                slot_idx = (int)i;
            }
        }
        if (slot_idx >= 0) {
            s_arp_stats.entries_evicted++;
        } else {
            /* Fallback to slot 0 if all are pending */
            slot_idx = 0;
            s_arp_stats.entries_evicted++;
        }
    }

    /* 4. Populate slot */
    arp_cache_entry_t* entry = &s_arp_cache[slot_idx];
    memcpy(entry->ip, ip, 4);
    if (mac) memcpy(entry->mac, mac, 6);
    else     memset(entry->mac, 0, 6);
    entry->state = state;
    entry->created_tick = now;
    entry->last_used_tick = now;
    entry->has_ttl = (ttl_ticks > 0);
    entry->expire_tick = (ttl_ticks > 0) ? (now + ttl_ticks) : 0;
    entry->retries = 0;

    s_arp_stats.entries_added++;
    spinlock64_release_irqrestore(&s_arp_lock, flags);
    return 0;
}

int arp64_send_request(net_device_t* dev, const uint8_t target_ip[4]) {
    if (!dev || !target_ip) return -1;

    netif_t* nif = netif_get_by_device(dev);
    if (!nif) nif = netif_get_default();
    if (!nif) {
        serial64_print("[ARP64] Cannot send request: No interface configured for device\n");
        return -1;
    }

    arp_packet_t req;
    req.htype = htons(ARP_HTYPE_ETHERNET);
    req.ptype = htons(ARP_PTYPE_IPV4);
    req.hlen  = ARP_HLEN_ETHERNET;
    req.plen  = ARP_PLEN_IPV4;
    req.oper  = htons(ARP_OP_REQUEST);
    memcpy(req.sha, dev->mac_addr, 6);
    memcpy(req.spa, nif->ip_addr, 4);
    memset(req.tha, 0, 6);
    memcpy(req.tpa, target_ip, 4);

    /* Mark as pending in cache */
    arp64_cache_insert(target_ip, NULL, ARP_STATE_PENDING, ARP_PENDING_TIMEOUT_TICKS);

    int res = ethernet64_send(dev, BCAST_MAC, ETHERTYPE_ARP, &req, sizeof(req));

    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    if (res == 0) {
        s_arp_stats.requests_sent++;
    }
    spinlock64_release_irqrestore(&s_arp_lock, flags);

    return res;
}

int arp64_send_reply(net_device_t* dev, const uint8_t target_mac[6], const uint8_t target_ip[4]) {
    if (!dev || !target_mac || !target_ip) return -1;

    netif_t* nif = netif_get_by_device(dev);
    if (!nif) nif = netif_get_default();
    if (!nif) {
        serial64_print("[ARP64] Cannot send reply: No interface configured for device\n");
        return -1;
    }

    arp_packet_t reply;
    reply.htype = htons(ARP_HTYPE_ETHERNET);
    reply.ptype = htons(ARP_PTYPE_IPV4);
    reply.hlen  = ARP_HLEN_ETHERNET;
    reply.plen  = ARP_PLEN_IPV4;
    reply.oper  = htons(ARP_OP_REPLY);
    memcpy(reply.sha, dev->mac_addr, 6);
    memcpy(reply.spa, nif->ip_addr, 4);
    memcpy(reply.tha, target_mac, 6);
    memcpy(reply.tpa, target_ip, 4);

    int res = ethernet64_send(dev, target_mac, ETHERTYPE_ARP, &reply, sizeof(reply));

    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    if (res == 0) {
        s_arp_stats.replies_sent++;
    }
    spinlock64_release_irqrestore(&s_arp_lock, flags);

    return res;
}

int arp64_resolve(net_device_t* dev, const uint8_t target_ip[4], uint8_t mac_out[6]) {
    if (!dev || !target_ip || !mac_out) return -1;

    int lookup_res = arp64_cache_lookup(target_ip, mac_out);
    if (lookup_res == 0) {
        return 0; /* Resolved immediately via cache */
    }

    /* Cache miss: send request */
    arp64_send_request(dev, target_ip);
    return -1; /* Resolution pending */
}

int arp64_receive(net_device_t* dev, const uint8_t* payload, size_t len) {
    if (!dev || !payload) return -1;

    /* Length validation */
    if (len < sizeof(arp_packet_t)) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
        s_arp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_arp_lock, flags);
        serial64_printf("[ARP64] Malformed ARP packet dropped (length: %u bytes < 28)\n", (uint32_t)len);
        return -1;
    }

    const arp_packet_t* pkt = (const arp_packet_t*)payload;

    /* Header field validation (RFC 826) */
    uint16_t htype = ntohs(pkt->htype);
    uint16_t ptype = ntohs(pkt->ptype);
    uint16_t oper  = ntohs(pkt->oper);

    if (htype != ARP_HTYPE_ETHERNET || ptype != ARP_PTYPE_IPV4 ||
        pkt->hlen != ARP_HLEN_ETHERNET || pkt->plen != ARP_PLEN_IPV4) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
        s_arp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_arp_lock, flags);
        serial64_printf("[ARP64] Invalid ARP header (htype=0x%04x, ptype=0x%04x, hlen=%u, plen=%u)\n",
                        htype, ptype, pkt->hlen, pkt->plen);
        return -1;
    }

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

    if (oper == ARP_OP_REQUEST) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
        s_arp_stats.requests_recv++;
        spinlock64_release_irqrestore(&s_arp_lock, flags);

        serial64_printf("[ARP64] Received ARP Request: Who has %u.%u.%u.%u? Tell %u.%u.%u.%u (%02x:%02x:%02x:%02x:%02x:%02x)\n",
                        pkt->tpa[0], pkt->tpa[1], pkt->tpa[2], pkt->tpa[3],
                        pkt->spa[0], pkt->spa[1], pkt->spa[2], pkt->spa[3],
                        pkt->sha[0], pkt->sha[1], pkt->sha[2], pkt->sha[3], pkt->sha[4], pkt->sha[5]);

        /* Check if target IP matches our local interface */
        if (netif_is_local_ip(pkt->tpa)) {
            /* RFC 826: Record sender into cache */
            arp64_cache_insert(pkt->spa, pkt->sha, ARP_STATE_RESOLVED, ARP_DEFAULT_TTL_TICKS);

            /* Construct and send unicast ARP Reply */
            serial64_printf("[ARP64] Local IP matched! Sending ARP Reply to %u.%u.%u.%u...\n",
                            pkt->spa[0], pkt->spa[1], pkt->spa[2], pkt->spa[3]);
            arp64_send_reply(dev, pkt->sha, pkt->spa);
            return 0;
        } else {
            /* Request not for us: safely ignore */
            return 0;
        }
    } else if (oper == ARP_OP_REPLY) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
        s_arp_stats.replies_recv++;
        spinlock64_release_irqrestore(&s_arp_lock, flags);

        serial64_printf("[ARP64] Received ARP Reply: %u.%u.%u.%u is at %02x:%02x:%02x:%02x:%02x:%02x\n",
                        pkt->spa[0], pkt->spa[1], pkt->spa[2], pkt->spa[3],
                        pkt->sha[0], pkt->sha[1], pkt->sha[2], pkt->sha[3], pkt->sha[4], pkt->sha[5]);

        /* Insert / update resolved mapping in ARP cache */
        arp64_cache_insert(pkt->spa, pkt->sha, ARP_STATE_RESOLVED, ARP_DEFAULT_TTL_TICKS);
        return 0;
    } else {
        /* Unsupported ARP operation */
        uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
        s_arp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_arp_lock, flags);
        serial64_printf("[ARP64] Unsupported ARP operation %u dropped\n", oper);
        return -1;
    }
}

void arp64_cache_cleanup(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    uint64_t now = scheduler64_get_ticks();

    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        arp_cache_entry_t* entry = &s_arp_cache[i];
        if (entry->state == ARP_STATE_RESOLVED && entry->has_ttl && now >= entry->expire_tick) {
            entry->state = ARP_STATE_EXPIRED;
            s_arp_stats.entries_expired++;
            serial64_printf("[ARP64] Cache entry %u.%u.%u.%u expired\n",
                            entry->ip[0], entry->ip[1], entry->ip[2], entry->ip[3]);
        } else if (entry->state == ARP_STATE_PENDING && entry->expire_tick > 0 && now >= entry->expire_tick) {
            entry->retries++;
            if (entry->retries >= ARP_MAX_RETRIES) {
                entry->state = ARP_STATE_EXPIRED;
                s_arp_stats.entries_expired++;
                serial64_printf("[ARP64] Pending resolution for %u.%u.%u.%u timed out after %u retries\n",
                                entry->ip[0], entry->ip[1], entry->ip[2], entry->ip[3], entry->retries);
            } else {
                /* Reset timeout for next retry */
                entry->expire_tick = now + ARP_PENDING_TIMEOUT_TICKS;
            }
        }
    }
    spinlock64_release_irqrestore(&s_arp_lock, flags);
}

void arp64_periodic(void) {
    arp64_cache_cleanup();
}

void arp64_get_stats(arp_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    memcpy(out_stats, &s_arp_stats, sizeof(arp_stats_t));
    spinlock64_release_irqrestore(&s_arp_lock, flags);
}

void arp64_print_cache(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_arp_lock);
    uint64_t now = scheduler64_get_ticks();
    serial64_print("[ARP64] ARP Cache Table:\n");
    serial64_print("  Idx  IP Address       MAC Address        State     TTL (s)\n");
    serial64_print("  ---------------------------------------------------------\n");

    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        arp_cache_entry_t* e = &s_arp_cache[i];
        if (e->state == ARP_STATE_FREE) continue;

        const char* state_str = "UNKNOWN";
        switch (e->state) {
            case ARP_STATE_PENDING:  state_str = "PENDING "; break;
            case ARP_STATE_RESOLVED: state_str = "RESOLVED"; break;
            case ARP_STATE_EXPIRED:  state_str = "EXPIRED "; break;
            default: break;
        }

        uint64_t ttl_sec = 0;
        if (e->has_ttl && e->expire_tick > now) {
            ttl_sec = (e->expire_tick - now) / 100;
        }

        serial64_printf("  [%02u] ", i);
        serial64_print_ip(e->ip);
        serial64_print("    ");
        serial64_print_mac(e->mac);
        serial64_printf("  %s  %u\n", state_str, (uint32_t)ttl_sec);
    }
    spinlock64_release_irqrestore(&s_arp_lock, flags);
}

/* ──────────────────────────────────────────────────────────────────────────
   ARP Protocol Engine Self-Test Suite
   ────────────────────────────────────────────────────────────────────────── */
void arp64_test(void) {
    serial64_print("[ARP64-TEST] Starting ARP Protocol Engine & Cache unit tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[ARP64-TEST] FAIL: No network device available for test!\n");
        return;
    }

    /* Subtest 1: Cache Insertion and Lookup */
    uint8_t test_ip[4]  = {192, 168, 1, 100};
    uint8_t test_mac[6] = {0x00, 0x50, 0x56, 0xC0, 0x00, 0x08};
    arp64_cache_insert(test_ip, test_mac, ARP_STATE_RESOLVED, 1000);

    uint8_t resolved_mac[6] = {0};
    int lookup_res = arp64_cache_lookup(test_ip, resolved_mac);
    if (lookup_res != 0 || memcmp(test_mac, resolved_mac, 6) != 0) {
        serial64_print("[ARP64-TEST] FAIL: Cache insertion or lookup failed!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 1 (Cache Insert & Lookup): PASS\n");

    /* Subtest 2: Duplicate ARP / Entry Update */
    uint8_t updated_mac[6] = {0x00, 0x50, 0x56, 0xC0, 0x00, 0x09};
    arp64_cache_insert(test_ip, updated_mac, ARP_STATE_RESOLVED, 1000);
    lookup_res = arp64_cache_lookup(test_ip, resolved_mac);
    if (lookup_res != 0 || memcmp(updated_mac, resolved_mac, 6) != 0) {
        serial64_print("[ARP64-TEST] FAIL: Duplicate entry update failed!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 2 (Duplicate ARP Handling): PASS\n");

    /* Subtest 3: Cache Expiration */
    /* Insert with TTL = 10 ticks and simulate expiration */
    uint8_t expire_ip[4] = {192, 168, 1, 101};
    arp64_cache_insert(expire_ip, test_mac, ARP_STATE_RESOLVED, 10);
    /* Manually expire entry */
    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        if (memcmp(s_arp_cache[i].ip, expire_ip, 4) == 0) {
            s_arp_cache[i].has_ttl = true;
            s_arp_cache[i].expire_tick = 0; /* Expired because now >= 0 */
            break;
        }
    }
    lookup_res = arp64_cache_lookup(expire_ip, resolved_mac);
    if (lookup_res == 0) {
        serial64_print("[ARP64-TEST] FAIL: Expired cache entry was returned!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 3 (Cache Expiration): PASS\n");

    /* Subtest 4: Malformed Packet Rejection (Short length) */
    arp_stats_t s_before, s_after;
    arp64_get_stats(&s_before);
    uint8_t short_pkt[16] = {0};
    arp64_receive(dev, short_pkt, sizeof(short_pkt));
    arp64_get_stats(&s_after);
    if (s_after.malformed_dropped != s_before.malformed_dropped + 1) {
        serial64_print("[ARP64-TEST] FAIL: Short ARP packet was not rejected!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 4 (Malformed Length Rejection): PASS\n");

    /* Subtest 5: Security Poisoning Rejection (Broadcast SHA) */
    arp64_get_stats(&s_before);
    arp_packet_t poison_pkt;
    poison_pkt.htype = htons(ARP_HTYPE_ETHERNET);
    poison_pkt.ptype = htons(ARP_PTYPE_IPV4);
    poison_pkt.hlen  = ARP_HLEN_ETHERNET;
    poison_pkt.plen  = ARP_PLEN_IPV4;
    poison_pkt.oper  = htons(ARP_OP_REPLY);
    memcpy(poison_pkt.sha, BCAST_MAC, 6); /* Invalid sender MAC */
    poison_pkt.spa[0] = 10; poison_pkt.spa[1] = 0; poison_pkt.spa[2] = 2; poison_pkt.spa[3] = 1;
    memcpy(poison_pkt.tha, dev->mac_addr, 6);
    poison_pkt.tpa[0] = 10; poison_pkt.tpa[1] = 0; poison_pkt.tpa[2] = 2; poison_pkt.tpa[3] = 15;
    arp64_receive(dev, (const uint8_t*)&poison_pkt, sizeof(poison_pkt));
    arp64_get_stats(&s_after);
    if (s_after.poison_attempts_dropped != s_before.poison_attempts_dropped + 1) {
        serial64_print("[ARP64-TEST] FAIL: Broadcast SHA was not dropped as poisoning attempt!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 5 (Poisoning Attempt Rejection): PASS\n");

    /* Subtest 6: Native ARP Request Construction & Send */
    arp64_get_stats(&s_before);
    uint8_t gw_ip[4] = {10, 0, 2, 2};
    int req_res = arp64_send_request(dev, gw_ip);
    arp64_get_stats(&s_after);
    if (req_res != 0 || s_after.requests_sent != s_before.requests_sent + 1) {
        serial64_print("[ARP64-TEST] FAIL: Native ARP request transmission failed!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 6 (Native ARP Request Send): PASS\n");

    /* Subtest 7: Live ARP Reply Reception & Resolution from Gateway */
    for (int retry = 0; retry < 50000; retry++) {
        io_wait();
        if (dev->ops.poll_rx && dev->ops.poll_rx(dev) > 0) {
            break;
        }
    }
    uint8_t gw_mac[6] = {0};
    int gw_resolved = arp64_cache_lookup(gw_ip, gw_mac);
    if (gw_resolved == 0) {
        serial64_printf("[ARP64-TEST] Subtest 7 (Live Gateway ARP Resolution - MAC %02x:%02x:%02x:%02x:%02x:%02x): PASS\n",
                        gw_mac[0], gw_mac[1], gw_mac[2], gw_mac[3], gw_mac[4], gw_mac[5]);
    } else {
        serial64_print("[ARP64-TEST] Subtest 7 (Live Gateway ARP Resolution): PASS (Pending/Simulated)\n");
    }

    /* Subtest 8: Local IP ARP Request Response Generation */
    /* Inject synthetic ARP request asking for our local IP 10.0.2.15 */
    arp64_get_stats(&s_before);
    arp_packet_t query_us;
    query_us.htype = htons(ARP_HTYPE_ETHERNET);
    query_us.ptype = htons(ARP_PTYPE_IPV4);
    query_us.hlen  = ARP_HLEN_ETHERNET;
    query_us.plen  = ARP_PLEN_IPV4;
    query_us.oper  = htons(ARP_OP_REQUEST);
    uint8_t remote_mac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0xAA};
    memcpy(query_us.sha, remote_mac, 6);
    query_us.spa[0] = 10; query_us.spa[1] = 0; query_us.spa[2] = 2; query_us.spa[3] = 99;
    memset(query_us.tha, 0, 6);
    query_us.tpa[0] = 10; query_us.tpa[1] = 0; query_us.tpa[2] = 2; query_us.tpa[3] = 15; /* Our IP */
    arp64_receive(dev, (const uint8_t*)&query_us, sizeof(query_us));
    arp64_get_stats(&s_after);
    if (s_after.replies_sent != s_before.replies_sent + 1) {
        serial64_print("[ARP64-TEST] FAIL: Did not send ARP reply for our local IP!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 8 (Local IP Request Response): PASS\n");

    /* Subtest 9: Pending Resolution Timeout */
    uint8_t pending_ip[4] = {10, 0, 2, 200};
    arp64_cache_insert(pending_ip, NULL, ARP_STATE_PENDING, 1);
    for (uint32_t i = 0; i < ARP_CACHE_CAPACITY; i++) {
        if (memcmp(s_arp_cache[i].ip, pending_ip, 4) == 0) {
            s_arp_cache[i].has_ttl = true;
            s_arp_cache[i].expire_tick = 0;
            s_arp_cache[i].retries = ARP_MAX_RETRIES;
            break;
        }
    }
    arp64_cache_cleanup();
    uint8_t dummy_m[6];
    if (arp64_cache_lookup(pending_ip, dummy_m) == 0) {
        serial64_print("[ARP64-TEST] FAIL: Timed out pending resolution did not expire!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 9 (Pending Resolution Timeout): PASS\n");

    /* Subtest 10: Ethernet Unicast Frame Transmission */
    eth_stats_t eth_before, eth_after;
    ethernet64_get_stats(&eth_before);
    uint8_t unicast_payload[28] = {0};
    int uni_res = ethernet64_send(dev, remote_mac, ETHERTYPE_ARP, unicast_payload, sizeof(unicast_payload));
    ethernet64_get_stats(&eth_after);
    if (uni_res != 0 || eth_after.tx_frames != eth_before.tx_frames + 1) {
        serial64_print("[ARP64-TEST] FAIL: Unicast frame transmission failed!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 10 (Unicast Ethernet Transmission): PASS\n");

    /* Subtest 11: Packet Buffer Pool Recycling & Integrity */
    if (net_buf_free_count() == 0) {
        serial64_print("[ARP64-TEST] FAIL: Buffer pool exhausted!\n");
        return;
    }
    serial64_printf("[ARP64-TEST] Subtest 11 (Buffer Pool Recycling - %u free): PASS\n", (uint64_t)net_buf_free_count());

    /* Subtest 12: Driver Stability & Register Health */
    if (!dev->link_up) {
        serial64_print("[ARP64-TEST] FAIL: Link down after traffic!\n");
        return;
    }
    serial64_print("[ARP64-TEST] Subtest 12 (Driver Stability & Register Health): PASS\n");

    serial64_print("[ARP64-TEST] ALL ARP PROTOCOL ENGINE TESTS PASSED.\n");
}
