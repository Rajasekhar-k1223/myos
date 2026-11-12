# ELSEA OS — Sprint 6 Phase 3: Report 04
# Layer 2/3 Convergence: ARP & IPv4 Engine Integration

## 1. Executive Summary

This report documents the architectural integration between the RFC 826 Address Resolution Protocol (ARP) engine developed in Sprint 6 Phase 2 and the native IPv4 engine developed in Sprint 6 Phase 3.

Seamless convergence between Layer 2 (MAC addressing) and Layer 3 (IP addressing) is achieved without blocking kernel threads or causing resource exhaustion.

---

## 2. Ingress & Egress Integration Pathways

### 2.1 Egress Path: Next-Hop MAC Resolution
When `ipv4_send()` prepares to transmit an IP packet onto the Ethernet network, it requires the destination MAC address for Ethernet frame encapsulation:

```c
const uint8_t* next_hop_ip = dst_ip;
if (!netif_is_same_subnet(nif, dst_ip)) {
    next_hop_ip = nif->gateway_ip;
}

uint8_t dst_mac[6];
int arp_res = arp64_resolve(dev, next_hop_ip, dst_mac);
if (arp_res != 0) {
    /* Cache miss: ARP request has been dispatched by arp64_resolve() */
    flags = spinlock64_acquire_irqsave(&s_ip_lock);
    s_ip_stats.tx_arp_unresolved++;
    spinlock64_release_irqrestore(&s_ip_lock, flags);
    return -1;
}
```

1. `arp64_resolve()` first inspects the ARP cache via `arp64_cache_lookup()`.
2. If `RESOLVED`, the MAC is returned immediately ($O(1)$ lookup).
3. If entry is absent or `EXPIRED`, `arp64_resolve()` sends an RFC 826 ARP Request (`Who has <next_hop_ip>? Tell 10.0.2.15`), creates a `PENDING` cache entry, and returns `-1`.
4. Subsequent retry attempts benefit from the resolved entry once the gateway or target host replies.

### 2.2 Ingress Path: Demultiplexing from Ethernet Layer
In `src/arch/x86_64/net/ethernet64.c`, the Ethernet receive routine `ethernet64_receive()` inspects the 16-bit EtherType field in the incoming 802.3 frame:

```c
switch (ethertype) {
    case ETHERTYPE_ARP:  /* 0x0806 */
        s_eth_stats.rx_arp++;
        arp64_receive(dev, payload, payload_len);
        break;

    case ETHERTYPE_IPV4: /* 0x0800 */
        s_eth_stats.rx_ipv4++;
        ipv4_receive(dev, payload, payload_len);
        break;

    default:
        s_eth_stats.rx_unknown_ethertype++;
        break;
}
```

This clean demultiplexing ensures that incoming ARP announcements and queries update the ARP cache autonomously, keeping MAC-to-IP mappings fresh for active IPv4 traffic.

---

## 3. Dynamic ARP Cache Pre-seeding & Runtime Learning

When live traffic flows, ARP replies from `10.0.2.2` dynamically populate the cache:
```
[ARP64] Received ARP Reply: 10.0.2.2 is at 52:55:0a:00:02:02
```
Subsequent IPv4 transmissions to external IP addresses immediately resolve `52:55:0a:00:02:02` from cache, requiring zero additional network requests.
