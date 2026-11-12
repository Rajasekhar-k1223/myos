#ifndef ELSEA_X86_64_ARP64_H
#define ELSEA_X86_64_ARP64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ARP_HTYPE_ETHERNET 1
#define ARP_PTYPE_IPV4     0x0800
#define ARP_HLEN_ETHERNET  6
#define ARP_PLEN_IPV4      4

#define ARP_OP_REQUEST     1
#define ARP_OP_REPLY       2

#define ARP_CACHE_CAPACITY 32
#define ARP_DEFAULT_TTL_TICKS 30000 /* 300 seconds at 100 Hz */
#define ARP_PENDING_TIMEOUT_TICKS 200 /* 2 seconds */
#define ARP_MAX_RETRIES    3

typedef enum {
    ARP_STATE_FREE = 0,
    ARP_STATE_PENDING,
    ARP_STATE_RESOLVED,
    ARP_STATE_EXPIRED
} arp_entry_state_t;

#pragma pack(push, 1)
typedef struct {
    uint16_t htype;
    uint16_t ptype;
    uint8_t  hlen;
    uint8_t  plen;
    uint16_t oper;
    uint8_t  sha[6];
    uint8_t  spa[4];
    uint8_t  tha[6];
    uint8_t  tpa[4];
} arp_packet_t;
#pragma pack(pop)

typedef struct {
    uint8_t           ip[4];
    uint8_t           mac[6];
    arp_entry_state_t state;
    bool              has_ttl;
    uint32_t          retries;
    uint64_t          created_tick;
    uint64_t          last_used_tick;
    uint64_t          expire_tick;
} arp_cache_entry_t;

typedef struct {
    uint64_t requests_sent;
    uint64_t requests_recv;
    uint64_t replies_sent;
    uint64_t replies_recv;
    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t entries_added;
    uint64_t entries_updated;
    uint64_t entries_evicted;
    uint64_t entries_expired;
    uint64_t malformed_dropped;
    uint64_t poison_attempts_dropped;
} arp_stats_t;

void        arp64_init(void);
int         arp64_receive(net_device_t* dev, const uint8_t* payload, size_t len);
int         arp64_send_request(net_device_t* dev, const uint8_t target_ip[4]);
int         arp64_send_reply(net_device_t* dev, const uint8_t target_mac[6], const uint8_t target_ip[4]);
int         arp64_resolve(net_device_t* dev, const uint8_t target_ip[4], uint8_t mac_out[6]);
int         arp64_cache_lookup(const uint8_t ip[4], uint8_t mac_out[6]);
int         arp64_cache_insert(const uint8_t ip[4], const uint8_t mac[6],
                               arp_entry_state_t state, uint32_t ttl_ticks);
void        arp64_cache_cleanup(void);
void        arp64_periodic(void);
void        arp64_get_stats(arp_stats_t* out_stats);
void        arp64_print_cache(void);
void        arp64_test(void);

#endif /* ELSEA_X86_64_ARP64_H */
