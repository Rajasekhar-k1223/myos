#include "udp64.h"
#include "ipv4_64.h"
#include "netif64.h"
#include "net_endian64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include <string.h>

static udp_stats_t    s_udp_stats;
static udp_endpoint_t s_endpoints[UDP_ENDPOINT_MAX];
static spinlock64_t   s_udp_lock = SPINLOCK64_INIT;

void udp64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);
    memset(&s_udp_stats, 0, sizeof(s_udp_stats));
    memset(s_endpoints, 0, sizeof(s_endpoints));
    spinlock64_release_irqrestore(&s_udp_lock, flags);
    serial64_print("[UDP] Initialized UDP Protocol Engine & Endpoint Subsystem\n");
}

static inline uint32_t udp_sum_words(const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t sum = 0;
    while (len > 1) {
        uint16_t w;
        memcpy(&w, p, 2);
        sum += w;
        p += 2;
        len -= 2;
    }
    if (len == 1) {
        sum += (uint16_t)*p;
    }
    return sum;
}

uint16_t udp64_calculate_checksum(const uint8_t src_ip[4], const uint8_t dst_ip[4],
                                  const udp_header_t* hdr, const void* payload, size_t payload_len) {
    if (!src_ip || !dst_ip || !hdr) return 0;

    size_t udp_len = sizeof(udp_header_t) + payload_len;

    /* Pseudo-Header (RFC 768) */
    udp_pseudo_header_t ph;
    memcpy(ph.src_ip, src_ip, 4);
    memcpy(ph.dst_ip, dst_ip, 4);
    ph.zero = 0;
    ph.protocol = 17; /* IPPROTO_UDP */
    ph.udp_length = htons((uint16_t)udp_len);

    uint32_t sum = udp_sum_words(&ph, sizeof(ph));

    /* UDP Header (checksum zeroed) */
    udp_header_t tmp_hdr = *hdr;
    tmp_hdr.checksum = 0;
    sum += udp_sum_words(&tmp_hdr, sizeof(tmp_hdr));

    /* Payload */
    if (payload && payload_len > 0) {
        sum += udp_sum_words(payload, payload_len);
    }

    /* Fold 32-bit into 16-bit one's complement */
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    uint16_t csum = (uint16_t)(~sum);
    return (csum == 0) ? 0xFFFF : csum;
}

int udp64_receive(net_device_t* dev, const uint8_t src_ip[4], const uint8_t dst_ip[4],
                  const uint8_t* payload, size_t len) {
    if (!dev || !src_ip || !dst_ip || !payload) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);

    /* 1. Header length verification */
    if (len < sizeof(udp_header_t)) {
        s_udp_stats.rx_bad_length++;
        spinlock64_release_irqrestore(&s_udp_lock, flags);
        serial64_printf("[UDP] Dropped malformed packet (%u bytes < 8)\n", (uint32_t)len);
        return -1;
    }

    const udp_header_t* hdr = (const udp_header_t*)payload;
    uint16_t udp_len = ntohs(hdr->length);

    /* 2. Payload length verification */
    if (udp_len < sizeof(udp_header_t) || udp_len > len) {
        s_udp_stats.rx_bad_length++;
        spinlock64_release_irqrestore(&s_udp_lock, flags);
        serial64_printf("[UDP] Dropped invalid length %u (buffer %u)\n", (uint32_t)udp_len, (uint32_t)len);
        return -1;
    }

    /* 3. Checksum verification */
    if (hdr->checksum != 0) {
        udp_pseudo_header_t ph;
        memcpy(ph.src_ip, src_ip, 4);
        memcpy(ph.dst_ip, dst_ip, 4);
        ph.zero = 0;
        ph.protocol = 17;
        ph.udp_length = htons(udp_len);

        uint32_t sum = udp_sum_words(&ph, sizeof(ph));
        sum += udp_sum_words(payload, udp_len);

        while (sum >> 16) {
            sum = (sum & 0xFFFF) + (sum >> 16);
        }

        if ((uint16_t)(~sum) != 0) {
            s_udp_stats.rx_bad_checksum++;
            spinlock64_release_irqrestore(&s_udp_lock, flags);
            serial64_print("[UDP] Dropped packet with invalid UDP checksum\n");
            return -1;
        }
    }

    s_udp_stats.rx_packets++;
    s_udp_stats.rx_bytes += udp_len;

    uint16_t src_port = ntohs(hdr->src_port);
    uint16_t dst_port = ntohs(hdr->dst_port);
    const uint8_t* udp_payload = payload + sizeof(udp_header_t);
    size_t udp_payload_len = udp_len - sizeof(udp_header_t);

    /* 4. Destination Port Demultiplexing */
    udp_rx_callback_t handler = NULL;
    for (int i = 0; i < UDP_ENDPOINT_MAX; i++) {
        if (s_endpoints[i].state != UDP_EP_STATE_FREE && s_endpoints[i].local_port == dst_port) {
            handler = s_endpoints[i].rx_handler;
            break;
        }
    }

    if (!handler) {
        s_udp_stats.rx_no_port++;
        spinlock64_release_irqrestore(&s_udp_lock, flags);
        return 0;
    }

    spinlock64_release_irqrestore(&s_udp_lock, flags);

    /* Deliver to registered endpoint callback */
    handler(dev, src_ip, src_port, dst_ip, dst_port, udp_payload, udp_payload_len);
    return 0;
}

int udp64_send(net_device_t* dev, const uint8_t src_ip[4], uint16_t src_port,
               const uint8_t dst_ip[4], uint16_t dst_port,
               const void* payload, size_t payload_len) {
    if (!dst_ip) return -1;
    if (payload_len > UDP_MAX_PAYLOAD) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);
        s_udp_stats.tx_dropped++;
        spinlock64_release_irqrestore(&s_udp_lock, flags);
        serial64_printf("[UDP] Payload %u exceeds UDP MTU %u\n", (uint32_t)payload_len, UDP_MAX_PAYLOAD);
        return -1;
    }

    netif_t* nif = dev ? netif_get_by_device(dev) : netif_get_default();
    static const uint8_t ZERO_IP[4] = {0, 0, 0, 0};
    const uint8_t* actual_src = src_ip ? src_ip : (nif ? nif->ip_addr : ZERO_IP);

    size_t total_udp_len = sizeof(udp_header_t) + payload_len;
    uint8_t pkt_buf[1500];
    udp_header_t* hdr = (udp_header_t*)pkt_buf;

    hdr->src_port = htons(src_port);
    hdr->dst_port = htons(dst_port);
    hdr->length = htons((uint16_t)total_udp_len);
    hdr->checksum = 0;

    if (payload && payload_len > 0) {
        memcpy(pkt_buf + sizeof(udp_header_t), payload, payload_len);
    }

    /* Compute UDP checksum with pseudo-header */
    hdr->checksum = udp64_calculate_checksum(actual_src, dst_ip, hdr, payload, payload_len);

    int ip_res = ipv4_send_ex(dev, actual_src, dst_ip, IPV4_PROTO_UDP, pkt_buf, total_udp_len);

    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);
    if (ip_res == 0) {
        s_udp_stats.tx_packets++;
        s_udp_stats.tx_bytes += total_udp_len;
    } else {
        s_udp_stats.tx_dropped++;
    }
    spinlock64_release_irqrestore(&s_udp_lock, flags);

    return ip_res;
}

udp_endpoint_t* udp64_bind(uint16_t port, udp_rx_callback_t rx_handler) {
    if (!rx_handler) return NULL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);

    /* Check if already bound */
    for (int i = 0; i < UDP_ENDPOINT_MAX; i++) {
        if (s_endpoints[i].state != UDP_EP_STATE_FREE && s_endpoints[i].local_port == port) {
            s_endpoints[i].rx_handler = rx_handler;
            spinlock64_release_irqrestore(&s_udp_lock, flags);
            return &s_endpoints[i];
        }
    }

    /* Allocate free slot */
    for (int i = 0; i < UDP_ENDPOINT_MAX; i++) {
        if (s_endpoints[i].state == UDP_EP_STATE_FREE) {
            s_endpoints[i].state = UDP_EP_STATE_BOUND;
            s_endpoints[i].local_port = port;
            s_endpoints[i].rx_handler = rx_handler;
            spinlock64_release_irqrestore(&s_udp_lock, flags);
            serial64_printf("[UDP] Bound endpoint on port %u (slot %d)\n", port, i);
            return &s_endpoints[i];
        }
    }

    spinlock64_release_irqrestore(&s_udp_lock, flags);
    serial64_printf("[UDP] Failed to bind port %u: Endpoint table full\n", port);
    return NULL;
}

int udp64_unbind(udp_endpoint_t* ep) {
    if (!ep) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);
    for (int i = 0; i < UDP_ENDPOINT_MAX; i++) {
        if (&s_endpoints[i] == ep) {
            s_endpoints[i].state = UDP_EP_STATE_FREE;
            s_endpoints[i].local_port = 0;
            s_endpoints[i].rx_handler = NULL;
            spinlock64_release_irqrestore(&s_udp_lock, flags);
            return 0;
        }
    }
    spinlock64_release_irqrestore(&s_udp_lock, flags);
    return -1;
}

void udp64_get_stats(udp_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_udp_lock);
    memcpy(out_stats, &s_udp_stats, sizeof(udp_stats_t));
    spinlock64_release_irqrestore(&s_udp_lock, flags);
}

void udp64_print_stats(void) {
    udp_stats_t s;
    udp64_get_stats(&s);
    serial64_print("[UDP] Protocol Statistics:\n");
    serial64_printf("      TX: %u packets (%u bytes), RX: %u packets (%u bytes)\n",
                    (uint32_t)s.tx_packets, (uint32_t)s.tx_bytes,
                    (uint32_t)s.rx_packets, (uint32_t)s.rx_bytes);
    serial64_printf("      Drops: bad_len=%u, bad_csum=%u, no_port=%u, tx_drop=%u\n",
                    (uint32_t)s.rx_bad_length, (uint32_t)s.rx_bad_checksum,
                    (uint32_t)s.rx_no_port, (uint32_t)s.tx_dropped);
}

/* ──────────────────────────────────────────────────────────────────────────
   In-Kernel UDP Unit Test Suite
   ────────────────────────────────────────────────────────────────────────── */
static volatile bool     s_test_rx_called = false;
static volatile uint16_t s_test_rx_port = 0;
static volatile size_t   s_test_rx_len = 0;

static void test_udp_handler(net_device_t* dev,
                             const uint8_t src_ip[4], uint16_t src_port,
                             const uint8_t dst_ip[4], uint16_t dst_port,
                             const uint8_t* payload, size_t len) {
    (void)dev; (void)src_ip; (void)src_port; (void)dst_ip; (void)payload;
    s_test_rx_called = true;
    s_test_rx_port = dst_port;
    s_test_rx_len = len;
}

void udp64_test(void) {
    serial64_print("[UDP-TEST] Starting UDP Protocol Engine unit tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[UDP-TEST] FAIL: No network device available!\n");
        return;
    }

    uint8_t src[4] = {10, 0, 2, 15};
    uint8_t dst[4] = {10, 0, 2, 2};
    uint8_t test_data[16] = "ELSEA UDP TEST";

    /* Subtest 1: Checksum calculation & packet assembly */
    udp_header_t hdr;
    hdr.src_port = htons(12345);
    hdr.dst_port = htons(8080);
    hdr.length = htons(sizeof(udp_header_t) + sizeof(test_data));
    hdr.checksum = 0;
    hdr.checksum = udp64_calculate_checksum(src, dst, &hdr, test_data, sizeof(test_data));
    if (hdr.checksum == 0) {
        serial64_print("[UDP-TEST] FAIL: Checksum returned zero!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 1 (UDP Header & Checksum Calculation): PASS\n");

    /* Subtest 2: Corrupted Checksum Rejection */
    udp_stats_t s_before, s_after;
    udp64_get_stats(&s_before);

    uint8_t bad_csum_pkt[sizeof(udp_header_t) + sizeof(test_data)];
    memcpy(bad_csum_pkt, &hdr, sizeof(hdr));
    memcpy(bad_csum_pkt + sizeof(hdr), test_data, sizeof(test_data));
    bad_csum_pkt[6] ^= 0xFF; /* Corrupt checksum byte */

    udp64_receive(dev, src, dst, bad_csum_pkt, sizeof(bad_csum_pkt));
    udp64_get_stats(&s_after);
    if (s_after.rx_bad_checksum != s_before.rx_bad_checksum + 1) {
        serial64_print("[UDP-TEST] FAIL: Corrupted checksum was not rejected!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 2 (Corrupted Checksum Rejection): PASS\n");

    /* Subtest 3: Zero Checksum Reception Acceptance (RFC 768) */
    udp_endpoint_t* test_ep = udp64_bind(8080, test_udp_handler);
    s_test_rx_called = false;
    udp64_get_stats(&s_before);

    uint8_t zero_csum_pkt[sizeof(udp_header_t) + sizeof(test_data)];
    memcpy(zero_csum_pkt, &hdr, sizeof(hdr));
    memcpy(zero_csum_pkt + sizeof(hdr), test_data, sizeof(test_data));
    zero_csum_pkt[6] = 0; zero_csum_pkt[7] = 0; /* Zero checksum */

    udp64_receive(dev, src, dst, zero_csum_pkt, sizeof(zero_csum_pkt));
    udp64_get_stats(&s_after);
    if (!s_test_rx_called || s_after.rx_packets != s_before.rx_packets + 1) {
        serial64_print("[UDP-TEST] FAIL: Zero checksum packet was not accepted per RFC 768!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 3 (Zero Checksum Acceptance per RFC 768): PASS\n");

    /* Subtest 4: Invalid Length Rejection */
    udp64_get_stats(&s_before);
    uint8_t short_pkt[6] = {0};
    udp64_receive(dev, src, dst, short_pkt, sizeof(short_pkt));
    udp64_get_stats(&s_after);
    if (s_after.rx_bad_length != s_before.rx_bad_length + 1) {
        serial64_print("[UDP-TEST] FAIL: Short UDP packet was not rejected!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 4 (Short Packet Length Rejection): PASS\n");

    /* Subtest 5: Endpoint Binding & Demultiplexing */
    s_test_rx_called = false;
    uint8_t valid_pkt[sizeof(udp_header_t) + sizeof(test_data)];
    memcpy(valid_pkt, &hdr, sizeof(hdr));
    memcpy(valid_pkt + sizeof(hdr), test_data, sizeof(test_data));
    udp64_receive(dev, src, dst, valid_pkt, sizeof(valid_pkt));
    if (!s_test_rx_called || s_test_rx_port != 8080 || s_test_rx_len != sizeof(test_data)) {
        serial64_print("[UDP-TEST] FAIL: Port demultiplexing to bound handler failed!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 5 (Port Demultiplexing to Bound Endpoint): PASS\n");

    /* Subtest 6: Unbound Port Dropping */
    udp64_unbind(test_ep);
    udp64_get_stats(&s_before);
    udp64_receive(dev, src, dst, valid_pkt, sizeof(valid_pkt));
    udp64_get_stats(&s_after);
    if (s_after.rx_no_port != s_before.rx_no_port + 1) {
        serial64_print("[UDP-TEST] FAIL: Unbound port was not dropped!\n");
        return;
    }
    serial64_print("[UDP-TEST] Subtest 6 (Unbound Port Safe Drop): PASS\n");

    serial64_print("[UDP-TEST] ALL UDP PROTOCOL TESTS PASSED.\n");
}
