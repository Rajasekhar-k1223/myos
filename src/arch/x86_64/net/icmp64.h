#ifndef ELSEA_X86_64_ICMP64_H
#define ELSEA_X86_64_ICMP64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ICMP_TYPE_ECHO_REPLY        0
#define ICMP_TYPE_DEST_UNREACHABLE  3
#define ICMP_TYPE_ECHO_REQUEST      8
#define ICMP_TYPE_TIME_EXCEEDED     11

#define ICMP_CODE_ECHO              0

#pragma pack(push, 1)
typedef struct {
    uint8_t  type;      /* ICMP Message Type */
    uint8_t  code;      /* ICMP Message Code */
    uint16_t checksum;  /* 16-bit Checksum */
    uint16_t id;        /* Identifier */
    uint16_t sequence;  /* Sequence Number */
} icmp_header_t;
#pragma pack(pop)

typedef struct {
    uint64_t echo_requests_sent;
    uint64_t echo_requests_recv;
    uint64_t echo_replies_sent;
    uint64_t echo_replies_recv;
    uint64_t bad_checksum_dropped;
    uint64_t malformed_dropped;
    uint64_t unsupported_type_dropped;
} icmp_stats_t;

typedef struct {
    uint32_t packets_transmitted;
    uint32_t packets_received;
    uint32_t packet_loss_pct;
    uint32_t min_rtt_ms;
    uint32_t max_rtt_ms;
    uint32_t avg_rtt_ms;
} ping_stats_t;

void icmp64_init(void);
int  icmp64_receive(net_device_t* dev, const uint8_t src_ip[4], const uint8_t* payload, size_t len);
int  icmp64_send_echo_request(net_device_t* dev, const uint8_t dst_ip[4],
                              uint16_t id, uint16_t seq, const void* payload, size_t payload_len);
int  icmp64_ping(const uint8_t dst_ip[4], uint32_t count, uint32_t timeout_ms, ping_stats_t* stats_out);
void icmp64_get_stats(icmp_stats_t* out_stats);
void icmp64_print_stats(void);
void icmp64_test(void);

#endif /* ELSEA_X86_64_ICMP64_H */
