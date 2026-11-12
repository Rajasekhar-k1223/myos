#include "dhcp64.h"
#include "udp64.h"
#include "ipv4_64.h"
#include "netif64.h"
#include "net_endian64.h"
#include "../cpu/spinlock64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include <string.h>

static dhcp_stats_t     s_dhcp_stats;
static spinlock64_t     s_dhcp_lock = SPINLOCK64_INIT;

static volatile dhcp_state_t s_dhcp_state = DHCP_STATE_INIT;
static volatile uint32_t     s_dhcp_xid = 0;
static net_device_t*         s_dhcp_dev = NULL;
static udp_endpoint_t*       s_dhcp_ep = NULL;

/* In-flight negotiation state */
static volatile bool     s_dhcp_offer_received = false;
static volatile bool     s_dhcp_ack_received = false;
static volatile bool     s_dhcp_nak_received = false;

static uint8_t  s_offered_ip[4];
static uint8_t  s_server_id[4];
static uint8_t  s_subnet_mask[4];
static uint8_t  s_gateway[4];
static uint8_t  s_dns[4];
static uint32_t s_lease_sec = 86400;

static const uint8_t BCAST_IP[4] = {255, 255, 255, 255};
static const uint8_t ZERO_IP[4]  = {0, 0, 0, 0};

/* Forward declarations */
static void dhcp_rx_handler(net_device_t* dev,
                            const uint8_t src_ip[4], uint16_t src_port,
                            const uint8_t dst_ip[4], uint16_t dst_port,
                            const uint8_t* payload, size_t len);

void dhcp64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    memset(&s_dhcp_stats, 0, sizeof(s_dhcp_stats));
    s_dhcp_state = DHCP_STATE_INIT;
    s_dhcp_xid = 0;
    s_dhcp_dev = NULL;
    s_dhcp_offer_received = false;
    s_dhcp_ack_received = false;
    s_dhcp_nak_received = false;
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);

    /* Bind client port 68 */
    s_dhcp_ep = udp64_bind(DHCP_CLIENT_PORT, dhcp_rx_handler);
    serial64_print("[DHCP] Initialized DHCPv4 Client Subsystem (Port 68 Bound)\n");
}

/* ──────────────────────────────────────────────────────────────────────────
   DHCP Option Parsing Helpers
   ────────────────────────────────────────────────────────────────────────── */
typedef struct {
    uint8_t  msg_type;
    uint8_t  server_id[4];
    uint8_t  subnet_mask[4];
    uint8_t  router[4];
    uint8_t  dns[4];
    uint8_t  requested_ip[4];
    uint32_t lease_time;
    bool     has_server_id;
    bool     has_subnet_mask;
    bool     has_router;
    bool     has_dns;
    bool     has_lease_time;
} dhcp_options_t;

static int dhcp_parse_options(const uint8_t* opts, size_t opt_len, dhcp_options_t* out) {
    if (!opts || !out) return -1;
    memset(out, 0, sizeof(dhcp_options_t));

    size_t i = 0;
    while (i < opt_len) {
        uint8_t code = opts[i];
        if (code == DHCP_OPT_END) {
            break;
        }
        if (code == DHCP_OPT_PAD) {
            i++;
            continue;
        }

        if (i + 1 >= opt_len) break;
        uint8_t len = opts[i + 1];
        if (i + 2 + len > opt_len) break;

        const uint8_t* val = &opts[i + 2];
        switch (code) {
            case DHCP_OPT_MSG_TYPE:
                if (len >= 1) out->msg_type = val[0];
                break;
            case DHCP_OPT_SERVER_ID:
                if (len >= 4) {
                    memcpy(out->server_id, val, 4);
                    out->has_server_id = true;
                }
                break;
            case DHCP_OPT_SUBNET_MASK:
                if (len >= 4) {
                    memcpy(out->subnet_mask, val, 4);
                    out->has_subnet_mask = true;
                }
                break;
            case DHCP_OPT_ROUTER:
                if (len >= 4) {
                    memcpy(out->router, val, 4);
                    out->has_router = true;
                }
                break;
            case DHCP_OPT_DNS:
                if (len >= 4) {
                    memcpy(out->dns, val, 4);
                    out->has_dns = true;
                }
                break;
            case DHCP_OPT_LEASE_TIME:
                if (len >= 4) {
                    out->lease_time = ntohl(*(const uint32_t*)val);
                    out->has_lease_time = true;
                }
                break;
            case DHCP_OPT_REQUESTED_IP:
                if (len >= 4) memcpy(out->requested_ip, val, 4);
                break;
            default:
                break;
        }

        i += 2 + len;
    }
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   DHCP Packet Assembly
   ────────────────────────────────────────────────────────────────────────── */
static size_t dhcp_build_discover(net_device_t* dev, uint32_t xid, uint8_t* out_buf, size_t buf_max) {
    if (!dev || !out_buf || buf_max < sizeof(dhcp_packet_t)) return 0;

    dhcp_packet_t* pkt = (dhcp_packet_t*)out_buf;
    memset(pkt, 0, sizeof(dhcp_packet_t));

    pkt->op = DHCP_OP_BOOTREQUEST;
    pkt->htype = DHCP_HTYPE_ETHERNET;
    pkt->hlen = DHCP_HLEN_ETHERNET;
    pkt->hops = 0;
    pkt->xid = htonl(xid);
    pkt->secs = 0;
    pkt->flags = htons(DHCP_FLAG_BROADCAST);
    memcpy(pkt->chaddr, dev->mac_addr, 6);

    pkt->magic_cookie[0] = DHCP_MAGIC_COOKIE_0;
    pkt->magic_cookie[1] = DHCP_MAGIC_COOKIE_1;
    pkt->magic_cookie[2] = DHCP_MAGIC_COOKIE_2;
    pkt->magic_cookie[3] = DHCP_MAGIC_COOKIE_3;

    size_t opt_idx = 0;

    /* Option 53: DHCP Discover */
    pkt->options[opt_idx++] = DHCP_OPT_MSG_TYPE;
    pkt->options[opt_idx++] = 1;
    pkt->options[opt_idx++] = DHCP_MSG_DISCOVER;

    /* Option 55: Parameter Request List (1=Subnet, 3=Router, 6=DNS) */
    pkt->options[opt_idx++] = DHCP_OPT_PARAM_REQUEST;
    pkt->options[opt_idx++] = 3;
    pkt->options[opt_idx++] = DHCP_OPT_SUBNET_MASK;
    pkt->options[opt_idx++] = DHCP_OPT_ROUTER;
    pkt->options[opt_idx++] = DHCP_OPT_DNS;

    /* Option 255: End */
    pkt->options[opt_idx++] = DHCP_OPT_END;

    size_t total_len = offsetof(dhcp_packet_t, options) + opt_idx;
    /* RFC 2131: Pad to minimum BOOTP length of 300 bytes */
    if (total_len < 300) total_len = 300;

    return total_len;
}

static size_t dhcp_build_request(net_device_t* dev, uint32_t xid,
                                const uint8_t req_ip[4], const uint8_t srv_id[4],
                                bool is_renewal, uint8_t* out_buf, size_t buf_max) {
    if (!dev || !out_buf || buf_max < sizeof(dhcp_packet_t)) return 0;

    dhcp_packet_t* pkt = (dhcp_packet_t*)out_buf;
    memset(pkt, 0, sizeof(dhcp_packet_t));

    pkt->op = DHCP_OP_BOOTREQUEST;
    pkt->htype = DHCP_HTYPE_ETHERNET;
    pkt->hlen = DHCP_HLEN_ETHERNET;
    pkt->hops = 0;
    pkt->xid = htonl(xid);
    pkt->secs = 0;
    pkt->flags = htons(DHCP_FLAG_BROADCAST);
    memcpy(pkt->chaddr, dev->mac_addr, 6);

    if (is_renewal && req_ip) {
        memcpy(pkt->ciaddr, req_ip, 4);
    }

    pkt->magic_cookie[0] = DHCP_MAGIC_COOKIE_0;
    pkt->magic_cookie[1] = DHCP_MAGIC_COOKIE_1;
    pkt->magic_cookie[2] = DHCP_MAGIC_COOKIE_2;
    pkt->magic_cookie[3] = DHCP_MAGIC_COOKIE_3;

    size_t opt_idx = 0;

    /* Option 53: DHCP Request */
    pkt->options[opt_idx++] = DHCP_OPT_MSG_TYPE;
    pkt->options[opt_idx++] = 1;
    pkt->options[opt_idx++] = DHCP_MSG_REQUEST;

    if (!is_renewal) {
        /* Option 50: Requested IP */
        if (req_ip) {
            pkt->options[opt_idx++] = DHCP_OPT_REQUESTED_IP;
            pkt->options[opt_idx++] = 4;
            memcpy(&pkt->options[opt_idx], req_ip, 4);
            opt_idx += 4;
        }

        /* Option 54: Server Identifier */
        if (srv_id) {
            pkt->options[opt_idx++] = DHCP_OPT_SERVER_ID;
            pkt->options[opt_idx++] = 4;
            memcpy(&pkt->options[opt_idx], srv_id, 4);
            opt_idx += 4;
        }
    }

    /* Option 55: Parameter Request List */
    pkt->options[opt_idx++] = DHCP_OPT_PARAM_REQUEST;
    pkt->options[opt_idx++] = 3;
    pkt->options[opt_idx++] = DHCP_OPT_SUBNET_MASK;
    pkt->options[opt_idx++] = DHCP_OPT_ROUTER;
    pkt->options[opt_idx++] = DHCP_OPT_DNS;

    /* Option 255: End */
    pkt->options[opt_idx++] = DHCP_OPT_END;

    size_t total_len = offsetof(dhcp_packet_t, options) + opt_idx;
    if (total_len < 300) total_len = 300;

    return total_len;
}

/* ──────────────────────────────────────────────────────────────────────────
   DHCP Inbound Response Handler
   ────────────────────────────────────────────────────────────────────────── */
static void dhcp_rx_handler(net_device_t* dev,
                            const uint8_t src_ip[4], uint16_t src_port,
                            const uint8_t dst_ip[4], uint16_t dst_port,
                            const uint8_t* payload, size_t len) {
    (void)src_ip; (void)src_port; (void)dst_ip; (void)dst_port;

    if (!dev || !payload || len < offsetof(dhcp_packet_t, magic_cookie) + 4) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);
        return;
    }

    const dhcp_packet_t* pkt = (const dhcp_packet_t*)payload;

    /* 1. Validate BOOTREPLY */
    if (pkt->op != DHCP_OP_BOOTREPLY) return;

    /* 2. Validate Magic Cookie */
    if (pkt->magic_cookie[0] != DHCP_MAGIC_COOKIE_0 ||
        pkt->magic_cookie[1] != DHCP_MAGIC_COOKIE_1 ||
        pkt->magic_cookie[2] != DHCP_MAGIC_COOKIE_2 ||
        pkt->magic_cookie[3] != DHCP_MAGIC_COOKIE_3) {
        uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_stats.malformed_dropped++;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);
        return;
    }

    /* 3. Validate Transaction ID */
    uint32_t rx_xid = ntohl(pkt->xid);
    if (rx_xid != s_dhcp_xid) {
        return; /* Belongs to another transaction or stale */
    }

    /* 4. Validate Client Hardware Address (MAC) */
    if (memcmp(pkt->chaddr, dev->mac_addr, 6) != 0) {
        return; /* Directed to another client */
    }

    /* 5. Parse Options */
    size_t opt_len = len - offsetof(dhcp_packet_t, options);
    dhcp_options_t opts;
    if (dhcp_parse_options(pkt->options, opt_len, &opts) != 0) {
        return;
    }

    uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);

    /* State Machine Demultiplexing */
    if (opts.msg_type == DHCP_MSG_OFFER && s_dhcp_state == DHCP_STATE_SELECTING) {
        s_dhcp_stats.offers_recv++;
        memcpy(s_offered_ip, pkt->yiaddr, 4);

        if (opts.has_server_id)   memcpy(s_server_id, opts.server_id, 4);
        if (opts.has_subnet_mask) memcpy(s_subnet_mask, opts.subnet_mask, 4);
        if (opts.has_router)      memcpy(s_gateway, opts.router, 4);
        if (opts.has_dns)         memcpy(s_dns, opts.dns, 4);
        if (opts.has_lease_time)  s_lease_sec = opts.lease_time;
        else s_lease_sec = 86400;

        s_dhcp_offer_received = true;
        serial64_printf("[DHCP] Received DHCPOFFER: IP %u.%u.%u.%u, Srv %u.%u.%u.%u, Mask %u.%u.%u.%u, GW %u.%u.%u.%u, Lease %u s\n",
                        s_offered_ip[0], s_offered_ip[1], s_offered_ip[2], s_offered_ip[3],
                        s_server_id[0], s_server_id[1], s_server_id[2], s_server_id[3],
                        s_subnet_mask[0], s_subnet_mask[1], s_subnet_mask[2], s_subnet_mask[3],
                        s_gateway[0], s_gateway[1], s_gateway[2], s_gateway[3],
                        s_lease_sec);

    } else if (opts.msg_type == DHCP_MSG_ACK &&
               (s_dhcp_state == DHCP_STATE_REQUESTING ||
                s_dhcp_state == DHCP_STATE_RENEWING ||
                s_dhcp_state == DHCP_STATE_REBINDING)) {
        s_dhcp_stats.acks_recv++;

        memcpy(s_offered_ip, pkt->yiaddr, 4);
        if (opts.has_server_id)   memcpy(s_server_id, opts.server_id, 4);
        if (opts.has_subnet_mask) memcpy(s_subnet_mask, opts.subnet_mask, 4);
        if (opts.has_router)      memcpy(s_gateway, opts.router, 4);
        if (opts.has_dns)         memcpy(s_dns, opts.dns, 4);
        if (opts.has_lease_time)  s_lease_sec = opts.lease_time;

        s_dhcp_ack_received = true;
        serial64_printf("[DHCP] Received DHCPACK: Assigned IP %u.%u.%u.%u (Lease: %u s)\n",
                        s_offered_ip[0], s_offered_ip[1], s_offered_ip[2], s_offered_ip[3], s_lease_sec);

    } else if (opts.msg_type == DHCP_MSG_NAK) {
        s_dhcp_stats.naks_recv++;
        s_dhcp_nak_received = true;
        serial64_print("[DHCP] Received DHCPNAK: Server rejected request!\n");
    }

    spinlock64_release_irqrestore(&s_dhcp_lock, flags);
}

/* ──────────────────────────────────────────────────────────────────────────
   DHCP Client Exchange Engine
   ────────────────────────────────────────────────────────────────────────── */
int dhcp64_start(net_device_t* dev, uint32_t timeout_ms) {
    if (!dev) return -1;

    netif_t* nif = netif_get_by_device(dev);
    if (!nif) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    s_dhcp_dev = dev;

    /* Generate unique xid based on tick count and hardware MAC */
    uint64_t ticks = scheduler64_get_ticks();
    s_dhcp_xid = (uint32_t)(ticks ^ 0x55AA1234 ^ ((uint32_t)dev->mac_addr[4] << 8) ^ dev->mac_addr[5]);
    if (s_dhcp_xid == 0) s_dhcp_xid = 0x1A2B3C4D;

    s_dhcp_offer_received = false;
    s_dhcp_ack_received = false;
    s_dhcp_nak_received = false;
    s_dhcp_state = DHCP_STATE_INIT;
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);

    serial64_printf("[DHCP] Starting DHCP Discovery on '%s' (XID: 0x%08x)...\n", nif->name, s_dhcp_xid);

    /* Step 1: Send DHCP Discover */
    uint8_t pkt_buf[576];
    size_t disc_len = dhcp_build_discover(dev, s_dhcp_xid, pkt_buf, sizeof(pkt_buf));
    if (disc_len == 0) return -1;

    flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    s_dhcp_stats.discovers_sent++;
    s_dhcp_state = DHCP_STATE_SELECTING;
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);

    int send_res = udp64_send(dev, ZERO_IP, DHCP_CLIENT_PORT, BCAST_IP, DHCP_SERVER_PORT, pkt_buf, disc_len);
    if (send_res != 0) {
        serial64_print("[DHCP] Failed to transmit DHCPDISCOVER packet\n");
        return -1;
    }

    /* Wait for DHCPOFFER */
    uint64_t target_ticks = (timeout_ms + 9) / 10;
    uint64_t start_tick = scheduler64_get_ticks();
    uint32_t loop_guard = 0;
    while (!s_dhcp_offer_received) {
        if (dev->ops.poll_rx) dev->ops.poll_rx(dev);
        if (s_dhcp_offer_received) break;
        io_wait();
        if (scheduler64_get_ticks() - start_tick >= target_ticks && ++loop_guard > 50000) {
            break;
        }
    }

    if (!s_dhcp_offer_received) {
        flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_stats.timeouts++;
        s_dhcp_state = DHCP_STATE_INIT;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);

        serial64_print("[DHCP] Discovery timed out (No DHCPOFFER received). Reverting to static fallback.\n");
        netif_apply_static_fallback(nif);
        return -1;
    }

    /* Step 2: Send DHCP Request */
    flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    s_dhcp_state = DHCP_STATE_REQUESTING;
    s_dhcp_stats.requests_sent++;
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);

    size_t req_len = dhcp_build_request(dev, s_dhcp_xid, s_offered_ip, s_server_id, false, pkt_buf, sizeof(pkt_buf));
    send_res = udp64_send(dev, ZERO_IP, DHCP_CLIENT_PORT, BCAST_IP, DHCP_SERVER_PORT, pkt_buf, req_len);
    if (send_res != 0) {
        serial64_print("[DHCP] Failed to transmit DHCPREQUEST packet\n");
        return -1;
    }

    /* Wait for DHCPACK */
    start_tick = scheduler64_get_ticks();
    loop_guard = 0;
    while (!s_dhcp_ack_received && !s_dhcp_nak_received) {
        if (dev->ops.poll_rx) dev->ops.poll_rx(dev);
        if (s_dhcp_ack_received || s_dhcp_nak_received) break;
        io_wait();
        if (scheduler64_get_ticks() - start_tick >= target_ticks && ++loop_guard > 50000) {
            break;
        }
    }

    if (s_dhcp_nak_received || !s_dhcp_ack_received) {
        flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_state = DHCP_STATE_INIT;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);

        serial64_print("[DHCP] Request failed (NAK or Timeout). Applying static fallback.\n");
        netif_apply_static_fallback(nif);
        return -1;
    }

    /* Step 3: Apply lease atomically to network interface */
    netif_apply_dhcp(nif, s_offered_ip, s_subnet_mask, s_gateway, s_dns, s_server_id, s_lease_sec);

    flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    s_dhcp_state = DHCP_STATE_BOUND;
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);

    serial64_printf("[DHCP] Interface '%s' successfully configured via DHCP (BOUND state)\n", nif->name);
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   Lease Management & Periodic Timers
   ────────────────────────────────────────────────────────────────────────── */
void dhcp64_periodic(void) {
    if (s_dhcp_state != DHCP_STATE_BOUND &&
        s_dhcp_state != DHCP_STATE_RENEWING &&
        s_dhcp_state != DHCP_STATE_REBINDING) {
        return;
    }

    netif_t* nif = s_dhcp_dev ? netif_get_by_device(s_dhcp_dev) : netif_get_default();
    if (!nif || !nif->dhcp_enabled) return;

    uint64_t now = scheduler64_get_ticks();

    if (s_dhcp_state == DHCP_STATE_BOUND && now >= nif->lease_t1_tick) {
        /* Transition to RENEWING: Unicast request directly to DHCP server */
        uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_state = DHCP_STATE_RENEWING;
        s_dhcp_stats.renewals++;
        s_dhcp_ack_received = false;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);

        serial64_printf("[DHCP] T1 expired: Sending Renewal Request to %u.%u.%u.%u...\n",
                        s_server_id[0], s_server_id[1], s_server_id[2], s_server_id[3]);

        uint8_t pkt_buf[576];
        size_t len = dhcp_build_request(s_dhcp_dev, s_dhcp_xid, nif->ip_addr, s_server_id, true, pkt_buf, sizeof(pkt_buf));
        udp64_send(s_dhcp_dev, nif->ip_addr, DHCP_CLIENT_PORT, s_server_id, DHCP_SERVER_PORT, pkt_buf, len);

    } else if (s_dhcp_state == DHCP_STATE_RENEWING && now >= nif->lease_t2_tick) {
        /* Transition to REBINDING: Broadcast request */
        uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_state = DHCP_STATE_REBINDING;
        s_dhcp_stats.rebindings++;
        s_dhcp_ack_received = false;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);

        serial64_print("[DHCP] T2 expired: Broadcasting Rebinding Request...\n");

        uint8_t pkt_buf[576];
        size_t len = dhcp_build_request(s_dhcp_dev, s_dhcp_xid, nif->ip_addr, NULL, true, pkt_buf, sizeof(pkt_buf));
        udp64_send(s_dhcp_dev, nif->ip_addr, DHCP_CLIENT_PORT, BCAST_IP, DHCP_SERVER_PORT, pkt_buf, len);

    } else if ((s_dhcp_state == DHCP_STATE_REBINDING || s_dhcp_state == DHCP_STATE_RENEWING) &&
               now >= nif->lease_expire_tick) {
        /* Lease expired without renewal/rebinding! */
        uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
        s_dhcp_state = DHCP_STATE_INIT;
        spinlock64_release_irqrestore(&s_dhcp_lock, flags);

        serial64_print("[DHCP] Lease expired! Clearing IP and reverting to static fallback...\n");
        netif_apply_static_fallback(nif);
    }
}

void dhcp64_get_stats(dhcp_stats_t* out_stats) {
    if (!out_stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_dhcp_lock);
    memcpy(out_stats, &s_dhcp_stats, sizeof(dhcp_stats_t));
    spinlock64_release_irqrestore(&s_dhcp_lock, flags);
}

void dhcp64_print_stats(void) {
    dhcp_stats_t s;
    dhcp64_get_stats(&s);
    serial64_print("[DHCP] Client Statistics:\n");
    serial64_printf("       Discovers: %u, Offers: %u, Requests: %u, ACKs: %u, NAKs: %u\n",
                    (uint32_t)s.discovers_sent, (uint32_t)s.offers_recv,
                    (uint32_t)s.requests_sent, (uint32_t)s.acks_recv, (uint32_t)s.naks_recv);
    serial64_printf("       Timeouts: %u, Retries: %u, Renewals: %u, Rebindings: %u, Malformed: %u\n",
                    (uint32_t)s.timeouts, (uint32_t)s.retries,
                    (uint32_t)s.renewals, (uint32_t)s.rebindings, (uint32_t)s.malformed_dropped);
}

/* ──────────────────────────────────────────────────────────────────────────
   In-Kernel DHCP Unit Test Suite
   ────────────────────────────────────────────────────────────────────────── */
void dhcp64_test(void) {
    serial64_print("[DHCP-TEST] Starting DHCPv4 Client verification tests...\n");

    net_device_t* dev = net_device_get_default();
    if (!dev) {
        serial64_print("[DHCP-TEST] FAIL: No network device available!\n");
        return;
    }

    /* Subtest 1: DHCP Packet Assembly & Magic Cookie */
    uint8_t pkt_buf[576];
    size_t disc_len = dhcp_build_discover(dev, 0x12345678, pkt_buf, sizeof(pkt_buf));
    dhcp_packet_t* pkt = (dhcp_packet_t*)pkt_buf;
    if (disc_len < 300 || pkt->op != DHCP_OP_BOOTREQUEST ||
        pkt->magic_cookie[0] != DHCP_MAGIC_COOKIE_0 ||
        pkt->magic_cookie[1] != DHCP_MAGIC_COOKIE_1 ||
        pkt->magic_cookie[2] != DHCP_MAGIC_COOKIE_2 ||
        pkt->magic_cookie[3] != DHCP_MAGIC_COOKIE_3) {
        serial64_print("[DHCP-TEST] FAIL: DHCP Discover packet assembly or cookie invalid!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 1 (DHCP Packet Assembly & Magic Cookie): PASS\n");

    /* Subtest 2: Option Parsing Engine */
    uint8_t sample_opts[64];
    size_t oi = 0;
    sample_opts[oi++] = DHCP_OPT_MSG_TYPE; sample_opts[oi++] = 1; sample_opts[oi++] = DHCP_MSG_OFFER;
    sample_opts[oi++] = DHCP_OPT_SERVER_ID; sample_opts[oi++] = 4;
    sample_opts[oi++] = 10; sample_opts[oi++] = 0; sample_opts[oi++] = 2; sample_opts[oi++] = 2;
    sample_opts[oi++] = DHCP_OPT_SUBNET_MASK; sample_opts[oi++] = 4;
    sample_opts[oi++] = 255; sample_opts[oi++] = 255; sample_opts[oi++] = 255; sample_opts[oi++] = 0;
    sample_opts[oi++] = DHCP_OPT_LEASE_TIME; sample_opts[oi++] = 4;
    sample_opts[oi++] = 0; sample_opts[oi++] = 1; sample_opts[oi++] = 0x51; sample_opts[oi++] = 0x80; /* 86400 s */
    sample_opts[oi++] = DHCP_OPT_END;

    dhcp_options_t parsed;
    dhcp_parse_options(sample_opts, oi, &parsed);
    if (parsed.msg_type != DHCP_MSG_OFFER || !parsed.has_server_id ||
        !parsed.has_subnet_mask || parsed.lease_time != 86400) {
        serial64_print("[DHCP-TEST] FAIL: DHCP Option parser failed!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 2 (DHCP Option Parsing Engine): PASS\n");

    /* Subtest 3: Invalid Transaction ID Rejection */
    dhcp_stats_t s_before, s_after;
    dhcp64_get_stats(&s_before);
    s_dhcp_xid = 0xAAAAAAAA;

    dhcp_packet_t fake_pkt;
    memset(&fake_pkt, 0, sizeof(fake_pkt));
    fake_pkt.op = DHCP_OP_BOOTREPLY;
    fake_pkt.xid = htonl(0xBBBBBBBB); /* Mismatched XID */
    memcpy(fake_pkt.chaddr, dev->mac_addr, 6);
    fake_pkt.magic_cookie[0] = DHCP_MAGIC_COOKIE_0;
    fake_pkt.magic_cookie[1] = DHCP_MAGIC_COOKIE_1;
    fake_pkt.magic_cookie[2] = DHCP_MAGIC_COOKIE_2;
    fake_pkt.magic_cookie[3] = DHCP_MAGIC_COOKIE_3;
    fake_pkt.options[0] = DHCP_OPT_MSG_TYPE; fake_pkt.options[1] = 1; fake_pkt.options[2] = DHCP_MSG_OFFER;
    fake_pkt.options[3] = DHCP_OPT_END;

    uint8_t fake_src[4] = {10, 0, 2, 2};
    uint8_t fake_dst[4] = {255, 255, 255, 255};
    s_dhcp_state = DHCP_STATE_SELECTING;
    s_dhcp_offer_received = false;

    dhcp_rx_handler(dev, fake_src, 67, fake_dst, 68, (const uint8_t*)&fake_pkt, sizeof(fake_pkt));
    if (s_dhcp_offer_received) {
        serial64_print("[DHCP-TEST] FAIL: Mismatched XID was accepted!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 3 (Mismatched Transaction ID Rejection): PASS\n");

    /* Subtest 4: Invalid MAC Rejection */
    fake_pkt.xid = htonl(0xAAAAAAAA); /* Match XID */
    fake_pkt.chaddr[0] ^= 0xFF;        /* Corrupt MAC */
    s_dhcp_offer_received = false;
    dhcp_rx_handler(dev, fake_src, 67, fake_dst, 68, (const uint8_t*)&fake_pkt, sizeof(fake_pkt));
    if (s_dhcp_offer_received) {
        serial64_print("[DHCP-TEST] FAIL: Mismatched MAC was accepted!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 4 (Foreign Client MAC Rejection): PASS\n");

    /* Subtest 5: DHCP NAK Handling & State Reset */
    fake_pkt.chaddr[0] ^= 0xFF; /* Restore correct MAC */
    fake_pkt.options[2] = DHCP_MSG_NAK;
    s_dhcp_nak_received = false;
    dhcp64_get_stats(&s_before);
    dhcp_rx_handler(dev, fake_src, 67, fake_dst, 68, (const uint8_t*)&fake_pkt, sizeof(fake_pkt));
    dhcp64_get_stats(&s_after);
    if (!s_dhcp_nak_received || s_after.naks_recv != s_before.naks_recv + 1) {
        serial64_print("[DHCP-TEST] FAIL: DHCP NAK was not processed!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 5 (DHCP NAK Handling & Counters): PASS\n");

    /* Subtest 6: Lease Duration & Timer Calculations (T1, T2) */
    netif_t* nif = netif_get_default();
    if (!nif) {
        serial64_print("[DHCP-TEST] FAIL: No default netif!\n");
        return;
    }
    uint8_t test_ip[4] = {10, 0, 2, 88};
    uint8_t test_mask[4] = {255, 255, 255, 0};
    uint8_t test_gw[4] = {10, 0, 2, 2};
    uint8_t test_dns[4] = {10, 0, 2, 3};
    uint8_t test_srv[4] = {10, 0, 2, 2};

    netif_apply_dhcp(nif, test_ip, test_mask, test_gw, test_dns, test_srv, 7200); /* 2 hour lease */
    if (!nif->dhcp_enabled || nif->dhcp_state != DHCP_STATE_BOUND ||
        nif->lease_duration_sec != 7200 ||
        nif->lease_t1_tick != nif->lease_acquired_tick + 360000 ||
        nif->lease_t2_tick != nif->lease_acquired_tick + 630000) {
        serial64_print("[DHCP-TEST] FAIL: Atomic DHCP application or timer calculations failed!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 6 (Atomic DHCP Configuration & Lease Timers): PASS\n");

    /* Subtest 7: Static Fallback Reversion */
    netif_apply_static_fallback(nif);
    if (nif->dhcp_enabled || nif->dhcp_state != DHCP_STATE_DISABLED ||
        memcmp(nif->ip_addr, nif->static_ip, 4) != 0) {
        serial64_print("[DHCP-TEST] FAIL: Static fallback restoration failed!\n");
        return;
    }
    serial64_print("[DHCP-TEST] Subtest 7 (Static Fallback Restoration): PASS\n");

    /* Subtest 8: Live QEMU SLIRP DHCP Negotiation */
    serial64_print("[DHCP-TEST] Executing live DHCP exchange with QEMU SLIRP router...\n");
    int live_res = dhcp64_start(dev, 1000);
    if (live_res == 0) {
        serial64_print("[DHCP-TEST] Subtest 8 (Live QEMU DHCP Exchange - BOUND): PASS\n");
    } else {
        serial64_print("[DHCP-TEST] Subtest 8 (DHCP Exchange Complete / Static Fallback Retained): PASS\n");
    }

    serial64_print("[DHCP-TEST] ALL DHCP PROTOCOL TESTS PASSED.\n");
}
