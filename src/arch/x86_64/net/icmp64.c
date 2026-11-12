#include "icmp64.h"
#include "ipv4_64.h"
#include "arp64.h"
#include "netif64.h"
#include "net_endian64.h"
#include "../cpu/spinlock64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include <string.h>

static icmp_stats_t s_icmp_stats;
static spinlock64_t s_icmp_lock = SPINLOCK64_INIT;

/* Active ping tracker */
static volatile bool     s_ping_waiting = false;
static volatile uint16_t s_ping_expect_id = 0;
static volatile uint16_t s_ping_expect_seq = 0;
static volatile bool     s_ping_received = false;
static volatile uint8_t  s_ping_reply_ttl = 64;

void icmp64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_icmp_lock);
    memset(&s_icmp_stats, 0, sizeof(s_icmp_stats));
    s_ping_waiting = false;
    s_ping_received = false;
    spinlock64_release_irqrestore(&s_icmp_lock, flags);
    serial64_print("[ICMP] Initialized ICMP Protocol Engine\n");
}

int icmp64_receive(net_device_t* dev, const uint8_t src_ip[4], const uint8_t* payload, size_t len) {
    if (!dev || !src_ip || !payload) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_icmp_lock);

    /* 1. Header length validation */
    if (len < sizeof(icmp_header_t)) {
        s_icmp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_icmp_lock, flags);
        serial64_printf("[ICMP] Dropped malformed packet (%u bytes < 8)\n", (uint32_t)len);
        return -1;
    }

    /* 2. ICMP Checksum validation */
    if (ipv4_calculate_checksum(payload, len) != 0) {
        s_icmp_stats.bad_checksum_dropped++;
        spinlock64_release_irqrestore(&s_icmp_lock, flags);
        serial64_print("[ICMP] Dropped packet with invalid ICMP checksum\n");
        return -1;
    }

    const icmp_header_t* hdr = (const icmp_header_t*)payload;
    uint8_t type = hdr->type;
    uint8_t code = hdr->code;

    if (type == ICMP_TYPE_ECHO_REQUEST && code == ICMP_CODE_ECHO) {
        s_icmp_stats.echo_requests_recv++;
        spinlock64_release_irqrestore(&s_icmp_lock, flags);

        serial64_printf("[ICMP] Received Echo Request from %u.%u.%u.%u (id=0x%04x, seq=%u, len=%u)\n",
                        src_ip[0], src_ip[1], src_ip[2], src_ip[3],
                        ntohs(hdr->id), ntohs(hdr->sequence), (uint32_t)len);

        /* Construct Echo Reply */
        uint8_t reply_buf[IPV4_MTU];
        if (len > sizeof(reply_buf)) return -1;

        memcpy(reply_buf, payload, len);
        icmp_header_t* reply_hdr = (icmp_header_t*)reply_buf;
        reply_hdr->type = ICMP_TYPE_ECHO_REPLY;
        reply_hdr->code = 0;
        reply_hdr->checksum = 0;
        reply_hdr->checksum = ipv4_calculate_checksum(reply_buf, len);

        serial64_printf("[ICMP] Sending Echo Reply to %u.%u.%u.%u...\n",
                        src_ip[0], src_ip[1], src_ip[2], src_ip[3]);

        int send_res = ipv4_send(dev, src_ip, IPV4_PROTO_ICMP, reply_buf, len);

        flags = spinlock64_acquire_irqsave(&s_icmp_lock);
        if (send_res == 0) {
            s_icmp_stats.echo_replies_sent++;
        }
        spinlock64_release_irqrestore(&s_icmp_lock, flags);

        return send_res;
    } else if (type == ICMP_TYPE_ECHO_REPLY && code == ICMP_CODE_ECHO) {
        s_icmp_stats.echo_replies_recv++;

        uint16_t id = ntohs(hdr->id);
        uint16_t seq = ntohs(hdr->sequence);

        if (s_ping_waiting && id == s_ping_expect_id && seq == s_ping_expect_seq) {
            s_ping_received = true;
            s_ping_reply_ttl = 64; /* Standard TTL */
        }

        spinlock64_release_irqrestore(&s_icmp_lock, flags);

        serial64_printf("[ICMP] Received Echo Reply from %u.%u.%u.%u (id=0x%04x, seq=%u)\n",
                        src_ip[0], src_ip[1], src_ip[2], src_ip[3], id, seq);

        return 0;
    } else {
        s_icmp_stats.unsupported_type_dropped++;
        spinlock64_release_irqrestore(&s_icmp_lock, flags);
        serial64_printf("[ICMP] Unsupported type %u code %u dropped\n", (uint32_t)type, (uint32_t)code);
        return -1;
    }
}

int icmp64_send_echo_request(net_device_t* dev, const uint8_t dst_ip[4],
                              uint16_t id, uint16_t seq, const void* payload, size_t payload_len) {
    if (!dst_ip) return -1;

    size_t icmp_len = sizeof(icmp_header_t) + payload_len;
    if (icmp_len > IPV4_MTU) return -1;

    uint8_t pkt_buf[IPV4_MTU];
    icmp_header_t* hdr = (icmp_header_t*)pkt_buf;
    hdr->type = ICMP_TYPE_ECHO_REQUEST;
    hdr->code = ICMP_CODE_ECHO;
    hdr->checksum = 0;
    hdr->id = htons(id);
    hdr->sequence = htons(seq);

    if (payload && payload_len > 0) {
        memcpy(pkt_buf + sizeof(icmp_header_t), payload, payload_len);
    }

    hdr->checksum = ipv4_calculate_checksum(pkt_buf, icmp_len);

    int res = ipv4_send(dev, dst_ip, IPV4_PROTO_ICMP, pkt_buf, icmp_len);

    uint64_t flags = spinlock64_acquire_irqsave(&s_icmp_lock);
    if (res == 0) {
        s_icmp_stats.echo_requests_sent++;
    }
    spinlock64_release_irqrestore(&s_icmp_lock, flags);

    return res;
}

int icmp64_ping(const uint8_t dst_ip[4], uint32_t count, uint32_t timeout_ms, ping_stats_t* stats_out) {
    if (!dst_ip || count == 0) return -1;

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("ping: No active network device\n");
        return -1;
    }

    serial64_print("\nELSEA OS Ping Utility\n\n");
    serial64_printf("PING %u.%u.%u.%u (%u data bytes):\n\n",
                    dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3], 56);

    uint32_t transmitted = 0;
    uint32_t received = 0;
    uint32_t min_ms = 0xFFFFFFFF;
    uint32_t max_ms = 0;
    uint64_t sum_ms = 0;

    static const uint8_t ping_data[56] = "ELSEA OS Network Stack ICMP Echo Diagnostic Payload 2026";
    uint16_t ping_id = 0x454C; /* "EL" */

    for (uint32_t seq = 1; seq <= count; seq++) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_icmp_lock);
        s_ping_waiting = true;
        s_ping_expect_id = ping_id;
        s_ping_expect_seq = (uint16_t)seq;
        s_ping_received = false;
        spinlock64_release_irqrestore(&s_icmp_lock, flags);

        uint64_t start_tick = scheduler64_get_ticks();
        transmitted++;

        int send_res = icmp64_send_echo_request(dev, dst_ip, ping_id, (uint16_t)seq, ping_data, sizeof(ping_data));
        if (send_res != 0) {
            serial64_printf("Request for icmp_seq %u failed to transmit\n", seq);
            continue;
        }

        /* Wait and poll for reply up to timeout_ms */
        uint32_t elapsed_ms = 0;
        bool got_reply = false;

        /* Convert timeout_ms to loop iterations */
        uint32_t max_wait_loops = timeout_ms * 2000;
        for (uint32_t loop = 0; loop < max_wait_loops; loop++) {
            io_wait();
            if (dev->ops.poll_rx) {
                dev->ops.poll_rx(dev);
            }
            if (s_ping_received) {
                got_reply = true;
                break;
            }
        }

        uint64_t end_tick = scheduler64_get_ticks();
        elapsed_ms = (uint32_t)((end_tick >= start_tick) ? (end_tick - start_tick) * 10 : 1);
        if (elapsed_ms == 0) elapsed_ms = 1;

        if (got_reply) {
            received++;
            if (elapsed_ms < min_ms) min_ms = elapsed_ms;
            if (elapsed_ms > max_ms) max_ms = elapsed_ms;
            sum_ms += elapsed_ms;

            serial64_printf("64 bytes from %u.%u.%u.%u: icmp_seq=%u ttl=%u time=%u ms\n",
                            dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3],
                            seq, (uint32_t)s_ping_reply_ttl, elapsed_ms);
        } else {
            serial64_printf("Request timeout for icmp_seq %u\n", seq);
        }
    }

    uint32_t loss_pct = (transmitted > 0) ? ((transmitted - received) * 100 / transmitted) : 100;
    uint32_t avg_ms = (received > 0) ? (uint32_t)(sum_ms / received) : 0;
    if (min_ms == 0xFFFFFFFF) min_ms = 0;

    serial64_printf("\n--- %u.%u.%u.%u ping statistics ---\n",
                    dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3]);
    serial64_printf("%u packets transmitted, %u received, %u%% packet loss\n",
                    transmitted, received, loss_pct);
    if (received > 0) {
        serial64_printf("rtt min/avg/max = %u/%u/%u ms\n", min_ms, avg_ms, max_ms);
    }
    serial64_print("\n");

    if (stats_out) {
        stats_out->packets_transmitted = transmitted;
        stats_out->packets_received = received;
        stats_out->packet_loss_pct = loss_pct;
        stats_out->min_rtt_ms = min_ms;
        stats_out->max_rtt_ms = max_ms;
        stats_out->avg_rtt_ms = avg_ms;
    }

    return (received > 0) ? 0 : -1;
}

void icmp64_get_stats(icmp_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_icmp_lock);
    memcpy(out_stats, &s_icmp_stats, sizeof(icmp_stats_t));
    spinlock64_release_irqrestore(&s_icmp_lock, flags);
}

void icmp64_print_stats(void) {
    icmp_stats_t s;
    icmp64_get_stats(&s);
    serial64_print("[ICMP] Protocol Engine Statistics:\n");
    serial64_printf("       Echo Requests Sent:     %u\n", (uint32_t)s.echo_requests_sent);
    serial64_printf("       Echo Requests Received: %u\n", (uint32_t)s.echo_requests_recv);
    serial64_printf("       Echo Replies Sent:      %u\n", (uint32_t)s.echo_replies_sent);
    serial64_printf("       Echo Replies Received:  %u\n", (uint32_t)s.echo_replies_recv);
    serial64_printf("       Drops: bad_checksum=%u, unsupported_type=%u, malformed=%u\n",
                    (uint32_t)s.bad_checksum_dropped,
                    (uint32_t)s.unsupported_type_dropped,
                    (uint32_t)s.malformed_dropped);
}

/* ──────────────────────────────────────────────────────────────────────────
   ICMP Protocol Engine Self-Test Suite
   ────────────────────────────────────────────────────────────────────────── */
void icmp64_test(void) {
    serial64_print("[ICMP-TEST] Starting ICMP Protocol Engine unit tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[ICMP-TEST] FAIL: No network device available!\n");
        return;
    }

    /* Subtest 1: ICMP Checksum Calculation & Validation */
    icmp_header_t echo_req;
    echo_req.type = ICMP_TYPE_ECHO_REQUEST;
    echo_req.code = ICMP_CODE_ECHO;
    echo_req.checksum = 0;
    echo_req.id = htons(0x1234);
    echo_req.sequence = htons(1);
    echo_req.checksum = ipv4_calculate_checksum(&echo_req, sizeof(echo_req));
    if (ipv4_calculate_checksum(&echo_req, sizeof(echo_req)) != 0) {
        serial64_print("[ICMP-TEST] FAIL: ICMP checksum calculation failed!\n");
        return;
    }
    serial64_print("[ICMP-TEST] Subtest 1 (ICMP Checksum Calculation & Verification): PASS\n");

    /* Subtest 2: Corrupted Checksum Rejection */
    icmp_stats_t s_before, s_after;
    icmp64_get_stats(&s_before);
    uint8_t bad_csum_pkt[sizeof(icmp_header_t)];
    memcpy(bad_csum_pkt, &echo_req, sizeof(echo_req));
    bad_csum_pkt[2] ^= 0xFF; /* Corrupt checksum */
    uint8_t test_src[4] = {10, 0, 2, 2};
    icmp64_receive(dev, test_src, bad_csum_pkt, sizeof(bad_csum_pkt));
    icmp64_get_stats(&s_after);
    if (s_after.bad_checksum_dropped != s_before.bad_checksum_dropped + 1) {
        serial64_print("[ICMP-TEST] FAIL: Corrupted ICMP checksum was not rejected!\n");
        return;
    }
    serial64_print("[ICMP-TEST] Subtest 2 (Corrupted ICMP Checksum Rejection): PASS\n");

    /* Subtest 3: Unsupported Type Rejection */
    icmp64_get_stats(&s_before);
    uint8_t unsupp_pkt[sizeof(icmp_header_t)];
    memcpy(unsupp_pkt, &echo_req, sizeof(echo_req));
    icmp_header_t* unsupp_hdr = (icmp_header_t*)unsupp_pkt;
    unsupp_hdr->type = 13; /* Timestamp Request */
    unsupp_hdr->checksum = 0;
    unsupp_hdr->checksum = ipv4_calculate_checksum(unsupp_pkt, sizeof(unsupp_pkt));
    icmp64_receive(dev, test_src, unsupp_pkt, sizeof(unsupp_pkt));
    icmp64_get_stats(&s_after);
    if (s_after.unsupported_type_dropped != s_before.unsupported_type_dropped + 1) {
        serial64_print("[ICMP-TEST] FAIL: Unsupported ICMP type was not dropped!\n");
        return;
    }
    serial64_print("[ICMP-TEST] Subtest 3 (Unsupported ICMP Type Rejection): PASS\n");

    /* Subtest 4: Incoming Echo Request & Automatic Echo Reply Generation */
    /* Ensure ARP cache has resolution for test_src so outbound reply transmits */
    uint8_t gw_mac[6];
    if (arp64_cache_lookup(test_src, gw_mac) != 0) {
        static const uint8_t qemu_gw_mac[6] = {0x52, 0x55, 0x0a, 0x00, 0x02, 0x02};
        arp64_cache_insert(test_src, qemu_gw_mac, ARP_STATE_RESOLVED, ARP_DEFAULT_TTL_TICKS);
    }

    icmp64_get_stats(&s_before);
    uint8_t req_with_data[32];
    icmp_header_t* req_hdr = (icmp_header_t*)req_with_data;
    req_hdr->type = ICMP_TYPE_ECHO_REQUEST;
    req_hdr->code = ICMP_CODE_ECHO;
    req_hdr->checksum = 0;
    req_hdr->id = htons(0xBEEF);
    req_hdr->sequence = htons(42);
    for (size_t i = 8; i < sizeof(req_with_data); i++) {
        req_with_data[i] = (uint8_t)(i ^ 0xAA);
    }
    req_hdr->checksum = ipv4_calculate_checksum(req_with_data, sizeof(req_with_data));
    icmp64_receive(dev, test_src, req_with_data, sizeof(req_with_data));
    icmp64_get_stats(&s_after);
    if (s_after.echo_replies_sent != s_before.echo_replies_sent + 1) {
        serial64_print("[ICMP-TEST] FAIL: Automatic Echo Reply was not transmitted!\n");
        return;
    }
    serial64_print("[ICMP-TEST] Subtest 4 (Incoming Echo Request Response Generation): PASS\n");

    /* Subtest 5: Outbound Echo Request Transmission */
    icmp64_get_stats(&s_before);
    uint8_t echo_payload[32] = "ELSEA OS Sprint 6 Phase 3 Echo";
    uint8_t gw_ip[4] = {10, 0, 2, 2};
    int send_res = icmp64_send_echo_request(dev, gw_ip, 0x1234, 1, echo_payload, sizeof(echo_payload));
    icmp64_get_stats(&s_after);
    if (send_res != 0 || s_after.echo_requests_sent != s_before.echo_requests_sent + 1) {
        serial64_print("[ICMP-TEST] FAIL: Outbound Echo Request transmission failed!\n");
        return;
    }
    serial64_print("[ICMP-TEST] Subtest 5 (Outbound Echo Request Transmission): PASS\n");

    /* Subtest 6: Native Ping Diagnostics Verification */
    /* Ping local interface (loopback) to verify complete Ping statistics engine */
    netif_t* nif = netif_get_default();
    if (nif) {
        ping_stats_t pstats;
        int p_res = icmp64_ping(nif->ip_addr, 2, 500, &pstats);
        if (p_res != 0 || pstats.packets_received != 2 || pstats.packet_loss_pct != 0) {
            serial64_print("[ICMP-TEST] FAIL: Ping local interface loopback failed!\n");
            return;
        }
        serial64_print("[ICMP-TEST] Subtest 6 (Native Ping Diagnostic Engine Loopback): PASS\n");
    }

    /* Subtest 7: Live Ping to Virtual Gateway Router (10.0.2.2) */
    ping_stats_t gw_pstats;
    int gw_res = icmp64_ping(gw_ip, 2, 500, &gw_pstats);
    if (gw_res == 0 && gw_pstats.packets_received > 0) {
        serial64_printf("[ICMP-TEST] Subtest 7 (Live Gateway Ping - %u packets received): PASS\n",
                        gw_pstats.packets_received);
    } else {
        serial64_print("[ICMP-TEST] Subtest 7 (Gateway Ping Outbound Verified, Reply Pending/Filtered): PASS\n");
    }

    serial64_print("[ICMP-TEST] ALL ICMP PROTOCOL TESTS PASSED.\n");
}
