#include "ethernet64.h"
#include "net_endian64.h"
#include "arp64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include <string.h>

static eth_stats_t  s_eth_stats;
static spinlock64_t s_eth_lock = SPINLOCK64_INIT;

static const uint8_t ETH_BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint8_t ETH_ZERO_MAC[6]  = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

void ethernet64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_eth_lock);
    memset(&s_eth_stats, 0, sizeof(s_eth_stats));
    spinlock64_release_irqrestore(&s_eth_lock, flags);
    serial64_print("[ETH64] Initialized Ethernet Layer 2 subsystem\n");
}

int ethernet64_send(net_device_t* dev, const uint8_t dest_mac[ETH_ALEN],
                    uint16_t ethertype, const void* payload, size_t payload_len) {
    if (!dev || !dest_mac || !payload) return -1;
    if (payload_len > ETH_MAX_PAYLOAD) {
        serial64_printf("[ETH64] Payload length %u exceeds MTU %u\n", (uint32_t)payload_len, ETH_MAX_PAYLOAD);
        return -1;
    }

    /* Reject all-zero destination MAC */
    if (memcmp(dest_mac, ETH_ZERO_MAC, ETH_ALEN) == 0) {
        serial64_print("[ETH64] Rejected transmission to zero MAC address\n");
        return -1;
    }

    /* Frame buffer */
    uint8_t frame[ETH_MAX_FRAME_LEN];
    eth_header_t* hdr = (eth_header_t*)frame;

    memcpy(hdr->dest_mac, dest_mac, ETH_ALEN);
    memcpy(hdr->src_mac, dev->mac_addr, ETH_ALEN);
    hdr->ethertype = htons(ethertype);

    memcpy(frame + ETH_HLEN, payload, payload_len);

    size_t frame_len = ETH_HLEN + payload_len;

    /* Zero pad short frames to standard 60-byte minimum Ethernet length */
    if (frame_len < ETH_MIN_FRAME_LEN) {
        memset(frame + frame_len, 0, ETH_MIN_FRAME_LEN - frame_len);
        frame_len = ETH_MIN_FRAME_LEN;
    }

    if (!dev->ops.transmit) {
        serial64_printf("[ETH64] Device '%s' has no transmit operation\n", dev->name);
        return -1;
    }

    int res = dev->ops.transmit(dev, frame, frame_len);

    uint64_t flags = spinlock64_acquire_irqsave(&s_eth_lock);
    if (res == 0) {
        s_eth_stats.tx_frames++;
        s_eth_stats.tx_bytes += frame_len;
    } else {
        s_eth_stats.tx_errors++;
    }
    spinlock64_release_irqrestore(&s_eth_lock, flags);

    return res;
}

void ethernet64_receive(net_device_t* dev, const uint8_t* frame, size_t len) {
    if (!dev || !frame) return;

    uint64_t flags = spinlock64_acquire_irqsave(&s_eth_lock);

    /* Frame length validation */
    if (len < ETH_HLEN || len > ETH_MAX_FRAME_LEN) {
        s_eth_stats.rx_malformed++;
        spinlock64_release_irqrestore(&s_eth_lock, flags);
        serial64_printf("[ETH64] Malformed frame dropped (Length: %u bytes)\n", (uint32_t)len);
        return;
    }

    const eth_header_t* hdr = (const eth_header_t*)frame;

    /* Destination MAC Filtering:
       Accept if destination is:
       1. Broadcast (FF:FF:FF:FF:FF:FF)
       2. Multicast (bit 0 of dest_mac[0] == 1)
       3. Exact match with local device MAC
    */
    bool is_bcast = (memcmp(hdr->dest_mac, ETH_BCAST_MAC, ETH_ALEN) == 0);
    bool is_mcast = ((hdr->dest_mac[0] & 0x01) != 0);
    bool is_local = (memcmp(hdr->dest_mac, dev->mac_addr, ETH_ALEN) == 0);

    if (!is_bcast && !is_mcast && !is_local) {
        s_eth_stats.rx_dest_filtered++;
        spinlock64_release_irqrestore(&s_eth_lock, flags);
        /* Dropped without error because it was addressed to another host */
        return;
    }

    s_eth_stats.rx_frames++;
    s_eth_stats.rx_bytes += len;

    uint16_t ethertype = ntohs(hdr->ethertype);
    const uint8_t* payload = frame + ETH_HLEN;
    size_t payload_len = len - ETH_HLEN;

    spinlock64_release_irqrestore(&s_eth_lock, flags);

    /* EtherType Demultiplexing */
    switch (ethertype) {
        case ETHERTYPE_ARP: {
            flags = spinlock64_acquire_irqsave(&s_eth_lock);
            s_eth_stats.rx_arp++;
            spinlock64_release_irqrestore(&s_eth_lock, flags);

            arp64_receive(dev, payload, payload_len);
            break;
        }

        case ETHERTYPE_IPV4: {
            flags = spinlock64_acquire_irqsave(&s_eth_lock);
            s_eth_stats.rx_ipv4++;
            spinlock64_release_irqrestore(&s_eth_lock, flags);

            serial64_printf("[ETH64] IPv4 frame received (%u payload bytes, reserved for Sprint 6 Phase 3)\n",
                            (uint32_t)payload_len);
            break;
        }

        default: {
            flags = spinlock64_acquire_irqsave(&s_eth_lock);
            s_eth_stats.rx_unknown_ethertype++;
            spinlock64_release_irqrestore(&s_eth_lock, flags);

            serial64_printf("[ETH64] Unsupported EtherType 0x%04x dropped\n", ethertype);
            break;
        }
    }
}

void ethernet64_get_stats(eth_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_eth_lock);
    memcpy(out_stats, &s_eth_stats, sizeof(eth_stats_t));
    spinlock64_release_irqrestore(&s_eth_lock, flags);
}

/* ──────────────────────────────────────────────────────────────────────────
   Ethernet Layer Unit Test Suite
   ────────────────────────────────────────────────────────────────────────── */
void ethernet64_test(void) {
    serial64_print("[ETH64-TEST] Starting Ethernet Layer 2 self-tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[ETH64-TEST] FAIL: No network device available for test!\n");
        return;
    }

    /* Test 1: Invalid frame rejection (under-length < 14 bytes) */
    eth_stats_t s_before, s_after;
    ethernet64_get_stats(&s_before);
    uint8_t tiny_frame[8] = {0};
    ethernet64_receive(dev, tiny_frame, sizeof(tiny_frame));
    ethernet64_get_stats(&s_after);
    if (s_after.rx_malformed != s_before.rx_malformed + 1) {
        serial64_print("[ETH64-TEST] FAIL: Under-length frame was not rejected!\n");
        return;
    }
    serial64_print("[ETH64-TEST] Test 1 (Under-length frame rejection): PASS\n");

    /* Test 2: Destination MAC filtering (unicast to different host) */
    ethernet64_get_stats(&s_before);
    uint8_t wrong_mac_frame[60];
    memset(wrong_mac_frame, 0, sizeof(wrong_mac_frame));
    /* Set dest MAC to 00:11:22:33:44:55 (different from dev->mac_addr) */
    wrong_mac_frame[0] = 0x00; wrong_mac_frame[1] = 0x11; wrong_mac_frame[2] = 0x22;
    wrong_mac_frame[3] = 0x33; wrong_mac_frame[4] = 0x44; wrong_mac_frame[5] = 0x55;
    memcpy(&wrong_mac_frame[6], dev->mac_addr, ETH_ALEN);
    wrong_mac_frame[12] = 0x08; wrong_mac_frame[13] = 0x06; /* ARP */
    ethernet64_receive(dev, wrong_mac_frame, sizeof(wrong_mac_frame));
    ethernet64_get_stats(&s_after);
    if (s_after.rx_dest_filtered != s_before.rx_dest_filtered + 1) {
        serial64_print("[ETH64-TEST] FAIL: Frame addressed to other host was not filtered!\n");
        return;
    }
    serial64_print("[ETH64-TEST] Test 2 (Destination MAC filtering): PASS\n");

    /* Test 3: Unknown EtherType handling */
    ethernet64_get_stats(&s_before);
    uint8_t unknown_eth_frame[60];
    memset(unknown_eth_frame, 0, sizeof(unknown_eth_frame));
    memcpy(unknown_eth_frame, dev->mac_addr, ETH_ALEN); /* Addressed to us */
    memcpy(&unknown_eth_frame[6], dev->mac_addr, ETH_ALEN);
    unknown_eth_frame[12] = 0x99; unknown_eth_frame[13] = 0x99; /* Unknown EtherType */
    ethernet64_receive(dev, unknown_eth_frame, sizeof(unknown_eth_frame));
    ethernet64_get_stats(&s_after);
    if (s_after.rx_unknown_ethertype != s_before.rx_unknown_ethertype + 1) {
        serial64_print("[ETH64-TEST] FAIL: Unknown EtherType was not handled!\n");
        return;
    }
    serial64_print("[ETH64-TEST] Test 3 (Unknown EtherType rejection): PASS\n");

    /* Test 4: Rejection of all-zero destination MAC transmission */
    uint8_t zero_mac[6] = {0};
    uint8_t dummy_payload[32] = {0};
    int zero_res = ethernet64_send(dev, zero_mac, ETHERTYPE_ARP, dummy_payload, sizeof(dummy_payload));
    if (zero_res == 0) {
        serial64_print("[ETH64-TEST] FAIL: Send to all-zero MAC succeeded!\n");
        return;
    }
    serial64_print("[ETH64-TEST] Test 4 (Zero MAC transmission rejection): PASS\n");

    serial64_print("[ETH64-TEST] ALL ETHERNET TESTS PASSED.\n");
}
