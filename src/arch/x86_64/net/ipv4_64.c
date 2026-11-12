#include "ipv4_64.h"
#include "ethernet64.h"
#include "arp64.h"
#include "netif64.h"
#include "icmp64.h"
#include "udp64.h"
#include "tcp64.h"
#include "net_endian64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include <string.h>

static ipv4_stats_t  s_ip_stats;
static spinlock64_t  s_ip_lock = SPINLOCK64_INIT;
static volatile uint16_t s_ip_ident = 1;

void ipv4_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
    memset(&s_ip_stats, 0, sizeof(s_ip_stats));
    s_ip_ident = 1;
    spinlock64_release_irqrestore(&s_ip_lock, flags);
    serial64_print("[IPV4] Initialized IPv4 Protocol Engine\n");
}

uint16_t ipv4_calculate_checksum(const void* data, size_t len) {
    const uint16_t* ptr = (const uint16_t*)data;
    uint32_t sum = 0;
    while (len > 1) {
        sum += *ptr++;
        len -= 2;
    }
    if (len == 1) {
        sum += *(const uint8_t*)ptr;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)(~sum);
}

int ipv4_receive(net_device_t* dev, const uint8_t* payload, size_t len) {
    if (!dev || !payload) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);

    /* 1. Minimum header length check */
    if (len < IPV4_MIN_HLEN) {
        s_ip_stats.rx_malformed++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_printf("[IPV4] Dropped short packet (%u bytes < 20)\n", (uint32_t)len);
        return -1;
    }

    const ipv4_header_t* hdr = (const ipv4_header_t*)payload;

    /* 2. Version check (must be 4) */
    uint8_t version = (hdr->version_ihl >> 4);
    if (version != IPV4_VERSION) {
        s_ip_stats.rx_bad_version++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_printf("[IPV4] Dropped invalid version %u\n", (uint32_t)version);
        return -1;
    }

    /* 3. Internet Header Length (IHL) check */
    uint32_t ihl = (hdr->version_ihl & 0x0F) * 4;
    if (ihl < IPV4_MIN_HLEN || ihl > len) {
        s_ip_stats.rx_bad_length++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_printf("[IPV4] Dropped invalid IHL %u (len %u)\n", ihl, (uint32_t)len);
        return -1;
    }

    /* 4. Total length check */
    uint16_t total_len = ntohs(hdr->total_length);
    if (total_len < ihl || total_len > len) {
        s_ip_stats.rx_bad_length++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_printf("[IPV4] Dropped invalid total_length %u (len %u)\n", (uint32_t)total_len, (uint32_t)len);
        return -1;
    }

    /* 5. Header checksum validation */
    if (ipv4_calculate_checksum(hdr, ihl) != 0) {
        s_ip_stats.rx_bad_checksum++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_print("[IPV4] Dropped corrupted packet with bad header checksum\n");
        return -1;
    }

    /* 6. TTL check */
    if (hdr->ttl == 0) {
        s_ip_stats.rx_bad_ttl++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_print("[IPV4] Dropped expired packet with TTL=0\n");
        return -1;
    }

    /* 7. Fragmentation check (Section 5: reject unsupported fragments safely) */
    uint16_t flags_offset = ntohs(hdr->flags_offset);
    bool is_mf = ((flags_offset & IPV4_FLAG_MF) != 0);
    uint16_t frag_offset = (flags_offset & IPV4_OFFSET_MASK);
    if (is_mf || frag_offset != 0) {
        s_ip_stats.rx_fragments_dropped++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_print("[IPV4] Dropped fragmented IPv4 packet (fragmentation unsupported)\n");
        return -1;
    }

    /* 8. Destination address validation */
    static const uint8_t BCAST_IP[4] = {255, 255, 255, 255};
    bool is_bcast = (memcmp(hdr->dst_ip, BCAST_IP, 4) == 0);
    bool is_local = netif_is_local_ip(hdr->dst_ip);
    if (!is_local && !is_bcast) {
        s_ip_stats.rx_bad_dest++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        /* Dropped without error because packet was addressed to another IP */
        return -1;
    }

    /* Valid packet accepted */
    s_ip_stats.rx_packets++;
    s_ip_stats.rx_bytes += total_len;

    uint8_t protocol = hdr->protocol;
    const uint8_t* ip_payload = payload + ihl;
    size_t ip_payload_len = total_len - ihl;

    spinlock64_release_irqrestore(&s_ip_lock, flags);

    /* Protocol demultiplexing */
    switch (protocol) {
        case IPV4_PROTO_ICMP: {
            flags = spinlock64_acquire_irqsave(&s_ip_lock);
            s_ip_stats.rx_icmp++;
            spinlock64_release_irqrestore(&s_ip_lock, flags);

            return icmp64_receive(dev, hdr->src_ip, ip_payload, ip_payload_len);
        }

        case IPV4_PROTO_TCP: {
            flags = spinlock64_acquire_irqsave(&s_ip_lock);
            s_ip_stats.rx_tcp++;
            spinlock64_release_irqrestore(&s_ip_lock, flags);

            return tcp64_receive(dev, hdr->src_ip, hdr->dst_ip, ip_payload, ip_payload_len);
        }

        case IPV4_PROTO_UDP: {
            flags = spinlock64_acquire_irqsave(&s_ip_lock);
            s_ip_stats.rx_udp++;
            spinlock64_release_irqrestore(&s_ip_lock, flags);

            return udp64_receive(dev, hdr->src_ip, hdr->dst_ip, ip_payload, ip_payload_len);
        }

        default: {
            flags = spinlock64_acquire_irqsave(&s_ip_lock);
            s_ip_stats.rx_unsupported_proto++;
            spinlock64_release_irqrestore(&s_ip_lock, flags);

            serial64_printf("[IPV4] Unsupported IP protocol %u dropped\n", (uint32_t)protocol);
            return -1;
        }
    }
}

int ipv4_send_ex(net_device_t* dev, const uint8_t src_ip[4], const uint8_t dst_ip[4],
                   uint8_t protocol, const void* payload, size_t payload_len) {
    if (!dst_ip || !payload) return -1;

    netif_t* nif = dev ? netif_get_by_device(dev) : netif_get_default();
    if (!nif || !nif->is_up) {
        serial64_print("[IPV4] Cannot transmit: No active interface configured\n");
        return -1;
    }
    dev = nif->device;

    static const uint8_t ZERO_IP[4] = {0, 0, 0, 0};
    const uint8_t* actual_src = src_ip ? src_ip : (nif ? nif->ip_addr : ZERO_IP);

    /* MTU validation */
    size_t total_len = IPV4_MIN_HLEN + payload_len;
    if (total_len > dev->mtu || total_len > IPV4_MTU) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
        s_ip_stats.tx_dropped++;
        spinlock64_release_irqrestore(&s_ip_lock, flags);
        serial64_printf("[IPV4] Packet size %u exceeds MTU %u\n", (uint32_t)total_len, dev->mtu);
        return -1;
    }

    /* Check for local interface loopback */
    if (netif_is_local_ip(dst_ip)) {
        uint8_t loop_buf[IPV4_MTU];
        ipv4_header_t* hdr = (ipv4_header_t*)loop_buf;
        hdr->version_ihl = (4 << 4) | 5;
        hdr->dscp_ecn = 0;
        hdr->total_length = htons((uint16_t)total_len);
        hdr->identification = htons(s_ip_ident++);
        hdr->flags_offset = htons(IPV4_FLAG_DF);
        hdr->ttl = IPV4_DEFAULT_TTL;
        hdr->protocol = protocol;
        hdr->checksum = 0;
        memcpy(hdr->src_ip, actual_src, 4);
        memcpy(hdr->dst_ip, dst_ip, 4);
        hdr->checksum = ipv4_calculate_checksum(hdr, IPV4_MIN_HLEN);
        memcpy(loop_buf + IPV4_MIN_HLEN, payload, payload_len);

        uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
        s_ip_stats.tx_packets++;
        s_ip_stats.tx_bytes += total_len;
        spinlock64_release_irqrestore(&s_ip_lock, flags);

        /* Immediate local loopback delivery */
        return ipv4_receive(dev, loop_buf, total_len);
    }

    static const uint8_t IP_BCAST[4] = {255, 255, 255, 255};
    static const uint8_t ETH_BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t next_hop_mac[6];

    /* Broadcast destination handling: direct Ethernet broadcast without ARP */
    if (memcmp(dst_ip, IP_BCAST, 4) == 0) {
        memcpy(next_hop_mac, ETH_BCAST, 6);
    } else {
        /* Routing & Next-Hop Selection:
           - If destination is in local subnet: next hop is dst_ip
           - If destination is outside local subnet: next hop is nif->gateway
        */
        const uint8_t* next_hop_ip = dst_ip;
        if (!netif_is_same_subnet(nif, dst_ip)) {
            next_hop_ip = nif->gateway;
        }

        /* Resolve Next-Hop MAC address via ARP */
        int arp_res = arp64_resolve(dev, next_hop_ip, next_hop_mac);
        if (arp_res != 0) {
            uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
            s_ip_stats.tx_arp_unresolved++;
            spinlock64_release_irqrestore(&s_ip_lock, flags);

            serial64_printf("[IPV4] Next-hop MAC unresolved for %u.%u.%u.%u (ARP requested)\n",
                            next_hop_ip[0], next_hop_ip[1], next_hop_ip[2], next_hop_ip[3]);
            return -1;
        }
    }

    /* Construct IPv4 Packet Buffer */
    uint8_t pkt_buf[IPV4_MTU];
    ipv4_header_t* hdr = (ipv4_header_t*)pkt_buf;
    hdr->version_ihl = (4 << 4) | 5; /* IPv4, 20 bytes (5 words) */
    hdr->dscp_ecn = 0;
    hdr->total_length = htons((uint16_t)total_len);
    hdr->identification = htons(s_ip_ident++);
    hdr->flags_offset = htons(IPV4_FLAG_DF);
    hdr->ttl = IPV4_DEFAULT_TTL;
    hdr->protocol = protocol;
    hdr->checksum = 0;
    memcpy(hdr->src_ip, actual_src, 4);
    memcpy(hdr->dst_ip, dst_ip, 4);
    hdr->checksum = ipv4_calculate_checksum(hdr, IPV4_MIN_HLEN);

    memcpy(pkt_buf + IPV4_MIN_HLEN, payload, payload_len);

    /* Encapsulate and transmit through Ethernet Layer 2 */
    int eth_res = ethernet64_send(dev, next_hop_mac, ETHERTYPE_IPV4, pkt_buf, total_len);

    uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
    if (eth_res == 0) {
        s_ip_stats.tx_packets++;
        s_ip_stats.tx_bytes += total_len;
    } else {
        s_ip_stats.tx_dropped++;
    }
    spinlock64_release_irqrestore(&s_ip_lock, flags);

    return eth_res;
}

int ipv4_send(net_device_t* dev, const uint8_t dst_ip[4],
              uint8_t protocol, const void* payload, size_t payload_len) {
    return ipv4_send_ex(dev, NULL, dst_ip, protocol, payload, payload_len);
}

void ipv4_get_stats(ipv4_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_ip_lock);
    memcpy(out_stats, &s_ip_stats, sizeof(ipv4_stats_t));
    spinlock64_release_irqrestore(&s_ip_lock, flags);
}

void ipv4_print_stats(void) {
    ipv4_stats_t s;
    ipv4_get_stats(&s);
    serial64_print("[IPV4] Protocol Engine Statistics:\n");
    serial64_printf("       RX: %u packets (%u bytes), TX: %u packets (%u bytes)\n",
                    (uint32_t)s.rx_packets, (uint32_t)s.rx_bytes,
                    (uint32_t)s.tx_packets, (uint32_t)s.tx_bytes);
    serial64_printf("       RX Errors: malformed=%u, bad_csum=%u, bad_ver=%u, bad_len=%u, bad_dest=%u, bad_ttl=%u\n",
                    (uint32_t)s.rx_malformed, (uint32_t)s.rx_bad_checksum,
                    (uint32_t)s.rx_bad_version, (uint32_t)s.rx_bad_length,
                    (uint32_t)s.rx_bad_dest, (uint32_t)s.rx_bad_ttl);
    serial64_printf("       Protocols: ICMP=%u, TCP=%u, UDP=%u, unsupported=%u, fragments_dropped=%u\n",
                    (uint32_t)s.rx_icmp, (uint32_t)s.rx_tcp, (uint32_t)s.rx_udp, (uint32_t)s.rx_unsupported_proto,
                    (uint32_t)s.rx_fragments_dropped);
    serial64_printf("       TX Drops: arp_unresolved=%u, tx_dropped=%u\n",
                    (uint32_t)s.tx_arp_unresolved, (uint32_t)s.tx_dropped);
}

/* ──────────────────────────────────────────────────────────────────────────
   IPv4 Protocol Engine Self-Test Suite
   ────────────────────────────────────────────────────────────────────────── */
void ipv4_test(void) {
    serial64_print("[IPV4-TEST] Starting IPv4 Protocol Engine unit tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[IPV4-TEST] FAIL: No network device available!\n");
        return;
    }

    /* Subtest 1: Checksum calculation & verification */
    uint8_t sample_hdr[20] = {
        0x45, 0x00, 0x00, 0x14, /* Version/IHL (0x45), TOS (0), Total Length 20 */
        0x1c, 0x46, 0x40, 0x00, /* ID 0x1c46, DF flag (0x4000), Offset 0 */
        0x40, 0x01, 0x00, 0x00, /* TTL 64, Protocol 1 (ICMP), Checksum 0 */
        0x0a, 0x00, 0x02, 0x02, /* Src: 10.0.2.2 */
        0x0a, 0x00, 0x02, 0x0f  /* Dst: 10.0.2.15 (Local Interface IP) */
    };
    uint16_t calc_csum = ipv4_calculate_checksum(sample_hdr, 20);
    sample_hdr[10] = (uint8_t)(calc_csum & 0xFF);
    sample_hdr[11] = (uint8_t)(calc_csum >> 8);
    if (ipv4_calculate_checksum(sample_hdr, 20) != 0) {
        serial64_print("[IPV4-TEST] FAIL: RFC 791 header checksum verification failed!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 1 (IPv4 Header Checksum Calculation & Verify): PASS\n");

    /* Subtest 2: Corrupted checksum rejection */
    ipv4_stats_t s_before, s_after;
    ipv4_get_stats(&s_before);
    uint8_t bad_csum_hdr[20];
    memcpy(bad_csum_hdr, sample_hdr, 20);
    bad_csum_hdr[10] ^= 0xFF; /* Corrupt checksum byte */
    ipv4_receive(dev, bad_csum_hdr, sizeof(bad_csum_hdr));
    ipv4_get_stats(&s_after);
    if (s_after.rx_bad_checksum != s_before.rx_bad_checksum + 1) {
        serial64_print("[IPV4-TEST] FAIL: Corrupted checksum packet was not rejected!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 2 (Corrupted Checksum Rejection): PASS\n");

    /* Subtest 3: Invalid Version Rejection */
    ipv4_get_stats(&s_before);
    uint8_t bad_ver_hdr[20];
    memcpy(bad_ver_hdr, sample_hdr, 20);
    bad_ver_hdr[0] = 0x65; /* Version 6 */
    bad_ver_hdr[10] = 0; bad_ver_hdr[11] = 0;
    uint16_t c3 = ipv4_calculate_checksum(bad_ver_hdr, 20);
    bad_ver_hdr[10] = (uint8_t)(c3 & 0xFF); bad_ver_hdr[11] = (uint8_t)(c3 >> 8);
    ipv4_receive(dev, bad_ver_hdr, 20);
    ipv4_get_stats(&s_after);
    if (s_after.rx_bad_version != s_before.rx_bad_version + 1) {
        serial64_print("[IPV4-TEST] FAIL: Invalid version was not rejected!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 3 (Invalid Version Rejection): PASS\n");

    /* Subtest 4: Fragmented Packet Rejection */
    ipv4_get_stats(&s_before);
    uint8_t frag_hdr[20];
    memcpy(frag_hdr, sample_hdr, 20);
    frag_hdr[0] = 0x45;
    frag_hdr[6] = 0x20; /* More Fragments (MF) flag set */
    frag_hdr[10] = 0; frag_hdr[11] = 0;
    uint16_t c4 = ipv4_calculate_checksum(frag_hdr, 20);
    frag_hdr[10] = (uint8_t)(c4 & 0xFF); frag_hdr[11] = (uint8_t)(c4 >> 8);
    ipv4_receive(dev, frag_hdr, 20);
    ipv4_get_stats(&s_after);
    if (s_after.rx_fragments_dropped != s_before.rx_fragments_dropped + 1) {
        serial64_print("[IPV4-TEST] FAIL: Fragmented packet was not dropped safely!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 4 (Fragmentation Rejection): PASS\n");

    /* Subtest 5: Oversized MTU Rejection */
    ipv4_get_stats(&s_before);
    uint8_t huge_payload[1500] = {0};
    uint8_t test_dst[4] = {10, 0, 2, 2};
    int send_res = ipv4_send(dev, test_dst, IPV4_PROTO_ICMP, huge_payload, 1500); /* 1520 total > 1500 */
    ipv4_get_stats(&s_after);
    if (send_res == 0 || s_after.tx_dropped != s_before.tx_dropped + 1) {
        serial64_print("[IPV4-TEST] FAIL: Oversized MTU packet was not rejected!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 5 (Oversized MTU Rejection): PASS\n");

    /* Subtest 6: Same-Subnet vs Gateway Next-Hop Routing Decision */
    netif_t* nif = netif_get_default();
    if (!nif) {
        serial64_print("[IPV4-TEST] FAIL: No default netif configured!\n");
        return;
    }
    uint8_t same_sub_ip[4] = {10, 0, 2, 50};
    uint8_t diff_sub_ip[4] = {8, 8, 8, 8};
    bool same_ok = netif_is_same_subnet(nif, same_sub_ip);
    bool diff_ok = !netif_is_same_subnet(nif, diff_sub_ip);
    if (!same_ok || !diff_ok) {
        serial64_print("[IPV4-TEST] FAIL: Subnet comparison routing decision failed!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 6 (Subnet Routing Decision): PASS\n");

    /* Subtest 7: Destination Address Filtering & Broadcast Handling */
    ipv4_get_stats(&s_before);
    uint8_t foreign_dst_hdr[20];
    memcpy(foreign_dst_hdr, sample_hdr, 20);
    foreign_dst_hdr[16] = 192; foreign_dst_hdr[17] = 168; foreign_dst_hdr[18] = 50; foreign_dst_hdr[19] = 1;
    foreign_dst_hdr[10] = 0; foreign_dst_hdr[11] = 0;
    uint16_t c7 = ipv4_calculate_checksum(foreign_dst_hdr, 20);
    foreign_dst_hdr[10] = (uint8_t)(c7 & 0xFF); foreign_dst_hdr[11] = (uint8_t)(c7 >> 8);
    ipv4_receive(dev, foreign_dst_hdr, 20);
    ipv4_get_stats(&s_after);
    if (s_after.rx_bad_dest != s_before.rx_bad_dest + 1) {
        serial64_print("[IPV4-TEST] FAIL: Foreign destination IP was not dropped!\n");
        return;
    }
    serial64_print("[IPV4-TEST] Subtest 7 (Destination Address Matching & Filtering): PASS\n");

    serial64_print("[IPV4-TEST] ALL IPV4 PROTOCOL TESTS PASSED.\n");
}
