#ifndef ELSEA_X86_64_IPV4_64_H
#define ELSEA_X86_64_IPV4_64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define IPV4_VERSION           4
#define IPV4_MIN_HLEN          20
#define IPV4_DEFAULT_TTL       64
#define IPV4_MTU               1500

#define IPV4_PROTO_ICMP        1
#define IPV4_PROTO_TCP         6
#define IPV4_PROTO_UDP         17

#define IPV4_FLAG_DF           0x4000
#define IPV4_FLAG_MF           0x2000
#define IPV4_OFFSET_MASK       0x1FFF

#pragma pack(push, 1)
typedef struct {
    uint8_t  version_ihl;    /* Version (4 bits) + IHL in 32-bit words (4 bits) */
    uint8_t  dscp_ecn;       /* Type of Service / DSCP / ECN */
    uint16_t total_length;   /* Total Length (header + data) */
    uint16_t identification; /* Packet ID */
    uint16_t flags_offset;   /* Flags (3 bits) + Fragment Offset (13 bits) */
    uint8_t  ttl;            /* Time to Live */
    uint8_t  protocol;       /* Protocol (e.g. 1 for ICMP) */
    uint16_t checksum;       /* 16-bit Header Checksum */
    uint8_t  src_ip[4];      /* Source IPv4 address */
    uint8_t  dst_ip[4];      /* Destination IPv4 address */
} ipv4_header_t;
#pragma pack(pop)

typedef struct {
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_malformed;
    uint64_t rx_bad_checksum;
    uint64_t rx_bad_version;
    uint64_t rx_bad_length;
    uint64_t rx_bad_dest;
    uint64_t rx_bad_ttl;
    uint64_t rx_fragments_dropped;
    uint64_t rx_icmp;
    uint64_t rx_tcp;
    uint64_t rx_udp;
    uint64_t rx_unsupported_proto;
    uint64_t tx_arp_unresolved;
    uint64_t tx_dropped;
} ipv4_stats_t;

void     ipv4_init(void);
uint16_t ipv4_calculate_checksum(const void* data, size_t len);
int      ipv4_receive(net_device_t* dev, const uint8_t* payload, size_t len);
int      ipv4_send(net_device_t* dev, const uint8_t dst_ip[4],
                   uint8_t protocol, const void* payload, size_t payload_len);
int      ipv4_send_ex(net_device_t* dev, const uint8_t src_ip[4], const uint8_t dst_ip[4],
                      uint8_t protocol, const void* payload, size_t payload_len);
void     ipv4_get_stats(ipv4_stats_t* out_stats);
void     ipv4_print_stats(void);
void     ipv4_test(void);

#endif /* ELSEA_X86_64_IPV4_64_H */
