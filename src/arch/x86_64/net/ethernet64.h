#ifndef ELSEA_X86_64_ETHERNET64_H
#define ELSEA_X86_64_ETHERNET64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ETH_ALEN           6
#define ETH_HLEN           14
#define ETH_MIN_FRAME_LEN  60
#define ETH_MAX_FRAME_LEN  1518
#define ETH_MAX_PAYLOAD    1500

#define ETHERTYPE_IPV4     0x0800
#define ETHERTYPE_ARP      0x0806
#define ETHERTYPE_IPV6     0x86DD

#pragma pack(push, 1)
typedef struct {
    uint8_t  dest_mac[ETH_ALEN];
    uint8_t  src_mac[ETH_ALEN];
    uint16_t ethertype;
} eth_header_t;
#pragma pack(pop)

typedef struct {
    uint64_t rx_frames;
    uint64_t tx_frames;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_arp;
    uint64_t rx_ipv4;
    uint64_t rx_unknown_ethertype;
    uint64_t rx_dest_filtered;
    uint64_t rx_malformed;
    uint64_t tx_errors;
} eth_stats_t;

void ethernet64_init(void);
int  ethernet64_send(net_device_t* dev, const uint8_t dest_mac[ETH_ALEN],
                     uint16_t ethertype, const void* payload, size_t payload_len);
void ethernet64_receive(net_device_t* dev, const uint8_t* frame, size_t len);
void ethernet64_get_stats(eth_stats_t* out_stats);
void ethernet64_test(void);

#endif /* ELSEA_X86_64_ETHERNET64_H */
