#ifndef ELSEA_X86_64_NETIF64_H
#define ELSEA_X86_64_NETIF64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define NETIF_MAX 4
#define NETIF_NAME_MAX 16

typedef enum {
    DHCP_STATE_DISABLED = 0,
    DHCP_STATE_INIT,
    DHCP_STATE_SELECTING,
    DHCP_STATE_REQUESTING,
    DHCP_STATE_BOUND,
    DHCP_STATE_RENEWING,
    DHCP_STATE_REBINDING
} dhcp_state_t;

typedef struct netif {
    char          name[NETIF_NAME_MAX];
    net_device_t* device;
    uint8_t       ip_addr[4];
    uint8_t       netmask[4];
    uint8_t       gateway[4];
    uint8_t       dns_servers[2][4];
    bool          is_up;
    bool          dhcp_enabled;
    dhcp_state_t  dhcp_state;
    uint8_t       dhcp_server[4];
    uint32_t      lease_duration_sec;
    uint64_t      lease_acquired_tick;
    uint64_t      lease_t1_tick;
    uint64_t      lease_t2_tick;
    uint64_t      lease_expire_tick;

    /* Static fallback configuration */
    uint8_t       static_ip[4];
    uint8_t       static_netmask[4];
    uint8_t       static_gateway[4];
    uint8_t       static_dns[4];
} netif_t;

void     netif_init(void);
netif_t* netif_add(const char* name, net_device_t* dev,
                   const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]);
netif_t* netif_get_by_name(const char* name);
netif_t* netif_get_by_device(net_device_t* dev);
netif_t* netif_get_default(void);
int      netif_set_ip(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]);
int      netif_set_up(netif_t* nif, bool up);
int      netif_apply_dhcp(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4],
                          const uint8_t gw[4], const uint8_t dns[4], const uint8_t server_ip[4],
                          uint32_t lease_sec);
int      netif_apply_static(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4],
                            const uint8_t gw[4], const uint8_t dns1[4], const uint8_t dns2[4]);
int      netif_apply_static_fallback(netif_t* nif);
int      netif_validate_ipv4(const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4], const uint8_t dns1[4]);
int      netif_set_dns(netif_t* nif, const uint8_t dns1[4], const uint8_t dns2[4]);
int      netif_set_link(netif_t* nif, bool link_up);
int      netif_renew_dhcp(netif_t* nif);
bool     netif_is_local_ip(const uint8_t ip[4]);
bool     netif_is_same_subnet(const netif_t* nif, const uint8_t ip[4]);
void     netif_print_all(void);

#endif /* ELSEA_X86_64_NETIF64_H */
