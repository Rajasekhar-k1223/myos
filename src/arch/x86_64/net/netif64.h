#ifndef ELSEA_X86_64_NETIF64_H
#define ELSEA_X86_64_NETIF64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define NETIF_MAX 4
#define NETIF_NAME_MAX 16

typedef struct netif {
    char          name[NETIF_NAME_MAX];
    net_device_t* device;
    uint8_t       ip_addr[4];
    uint8_t       netmask[4];
    uint8_t       gateway[4];
    bool          is_up;
} netif_t;

void     netif_init(void);
netif_t* netif_add(const char* name, net_device_t* dev,
                   const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]);
netif_t* netif_get_by_name(const char* name);
netif_t* netif_get_by_device(net_device_t* dev);
netif_t* netif_get_default(void);
int      netif_set_ip(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]);
int      netif_set_up(netif_t* nif, bool up);
bool     netif_is_local_ip(const uint8_t ip[4]);
bool     netif_is_same_subnet(const netif_t* nif, const uint8_t ip[4]);
void     netif_print_all(void);

#endif /* ELSEA_X86_64_NETIF64_H */
