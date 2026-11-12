#ifndef ELSEA_X86_64_UDP64_H
#define ELSEA_X86_64_UDP64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define UDP_HLEN           8
#define UDP_MAX_PAYLOAD    (1500 - 20 - 8) /* MTU 1500 - IP 20 - UDP 8 = 1472 */
#define UDP_ENDPOINT_MAX   16

#pragma pack(push, 1)
typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t length;
    uint16_t checksum;
} udp_header_t;

typedef struct {
    uint8_t  src_ip[4];
    uint8_t  dst_ip[4];
    uint8_t  zero;
    uint8_t  protocol;
    uint16_t udp_length;
} udp_pseudo_header_t;
#pragma pack(pop)

typedef enum {
    UDP_EP_STATE_FREE = 0,
    UDP_EP_STATE_BOUND,
    UDP_EP_STATE_LISTENING
} udp_ep_state_t;

typedef void (*udp_rx_callback_t)(net_device_t* dev,
                                  const uint8_t src_ip[4], uint16_t src_port,
                                  const uint8_t dst_ip[4], uint16_t dst_port,
                                  const uint8_t* payload, size_t len);

typedef struct {
    uint8_t           local_ip[4];
    uint16_t          local_port;
    uint8_t           remote_ip[4];
    uint16_t          remote_port;
    udp_ep_state_t    state;
    udp_rx_callback_t rx_handler;
} udp_endpoint_t;

typedef struct {
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_bad_length;
    uint64_t rx_bad_checksum;
    uint64_t rx_no_port;
    uint64_t tx_dropped;
} udp_stats_t;

void            udp64_init(void);
uint16_t        udp64_calculate_checksum(const uint8_t src_ip[4], const uint8_t dst_ip[4],
                                         const udp_header_t* hdr, const void* payload, size_t payload_len);
int             udp64_receive(net_device_t* dev, const uint8_t src_ip[4], const uint8_t dst_ip[4],
                              const uint8_t* payload, size_t len);
int             udp64_send(net_device_t* dev, const uint8_t src_ip[4], uint16_t src_port,
                           const uint8_t dst_ip[4], uint16_t dst_port,
                           const void* payload, size_t payload_len);
udp_endpoint_t* udp64_bind(uint16_t port, udp_rx_callback_t rx_handler);
int             udp64_unbind(udp_endpoint_t* ep);
void            udp64_get_stats(udp_stats_t* out_stats);
void            udp64_print_stats(void);
void            udp64_test(void);

#endif /* ELSEA_X86_64_UDP64_H */

