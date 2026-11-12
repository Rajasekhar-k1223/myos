#ifndef ELSEA_X86_64_DHCP64_H
#define ELSEA_X86_64_DHCP64_H

#include "net_device.h"
#include "netif64.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DHCP_SERVER_PORT       67
#define DHCP_CLIENT_PORT       68

#define DHCP_OP_BOOTREQUEST    1
#define DHCP_OP_BOOTREPLY      2

#define DHCP_HTYPE_ETHERNET    1
#define DHCP_HLEN_ETHERNET     6

#define DHCP_FLAG_BROADCAST    0x8000

#define DHCP_MAGIC_COOKIE_0    0x63
#define DHCP_MAGIC_COOKIE_1    0x82
#define DHCP_MAGIC_COOKIE_2    0x53
#define DHCP_MAGIC_COOKIE_3    0x63

#define DHCP_OPT_PAD           0
#define DHCP_OPT_SUBNET_MASK   1
#define DHCP_OPT_ROUTER        3
#define DHCP_OPT_DNS           6
#define DHCP_OPT_REQUESTED_IP  50
#define DHCP_OPT_LEASE_TIME    51
#define DHCP_OPT_MSG_TYPE      53
#define DHCP_OPT_SERVER_ID     54
#define DHCP_OPT_PARAM_REQUEST 55
#define DHCP_OPT_END           255

#define DHCP_MSG_DISCOVER      1
#define DHCP_MSG_OFFER         2
#define DHCP_MSG_REQUEST       3
#define DHCP_MSG_DECLINE       4
#define DHCP_MSG_ACK           5
#define DHCP_MSG_NAK           6
#define DHCP_MSG_RELEASE       7
#define DHCP_MSG_INFORM        8

#pragma pack(push, 1)
typedef struct {
    uint8_t  op;              /* Message op code: 1 = BOOTREQUEST, 2 = BOOTREPLY */
    uint8_t  htype;           /* Hardware address type: 1 = Ethernet */
    uint8_t  hlen;            /* Hardware address length: 6 */
    uint8_t  hops;            /* Client hops: 0 */
    uint32_t xid;             /* Transaction ID */
    uint16_t secs;            /* Seconds elapsed */
    uint16_t flags;           /* Flags (0x8000 Broadcast) */
    uint8_t  ciaddr[4];       /* Client IP */
    uint8_t  yiaddr[4];       /* 'Your' (client) IP */
    uint8_t  siaddr[4];       /* Next server IP */
    uint8_t  giaddr[4];       /* Relay agent IP */
    uint8_t  chaddr[16];      /* Client hardware address */
    uint8_t  sname[64];       /* Server host name */
    uint8_t  file[128];       /* Boot file name */
    uint8_t  magic_cookie[4]; /* 0x63, 0x82, 0x53, 0x63 */
    uint8_t  options[308];    /* Optional parameters */
} dhcp_packet_t;
#pragma pack(pop)

typedef struct {
    uint64_t discovers_sent;
    uint64_t offers_recv;
    uint64_t requests_sent;
    uint64_t acks_recv;
    uint64_t naks_recv;
    uint64_t declines_sent;
    uint64_t releases_sent;
    uint64_t timeouts;
    uint64_t retries;
    uint64_t renewals;
    uint64_t rebindings;
    uint64_t malformed_dropped;
} dhcp_stats_t;

void        dhcp64_init(void);
int         dhcp64_start(net_device_t* dev, uint32_t timeout_ms);
void        dhcp64_periodic(void);
void        dhcp64_get_stats(dhcp_stats_t* out_stats);
void        dhcp64_print_stats(void);
void        dhcp64_test(void);

#endif /* ELSEA_X86_64_DHCP64_H */

