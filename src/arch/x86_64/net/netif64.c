#include "netif64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include <string.h>

static netif_t      s_interfaces[NETIF_MAX];
static uint32_t     s_interface_count = 0;
static spinlock64_t s_netif_lock = SPINLOCK64_INIT;

void netif_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    memset(s_interfaces, 0, sizeof(s_interfaces));
    s_interface_count = 0;
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    serial64_print("[NETIF] Initialized network interface subsystem\n");
}

netif_t* netif_add(const char* name, net_device_t* dev,
                   const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]) {
    if (!name || !dev) return NULL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    if (s_interface_count >= NETIF_MAX) {
        spinlock64_release_irqrestore(&s_netif_lock, flags);
        serial64_print("[NETIF] ERROR: Maximum network interfaces reached!\n");
        return NULL;
    }

    netif_t* nif = &s_interfaces[s_interface_count++];
    strncpy(nif->name, name, sizeof(nif->name) - 1);
    nif->device = dev;
    if (ip) {
        memcpy(nif->ip_addr, ip, 4);
        memcpy(nif->static_ip, ip, 4);
    }
    if (mask) {
        memcpy(nif->netmask, mask, 4);
        memcpy(nif->static_netmask, mask, 4);
    }
    if (gw) {
        memcpy(nif->gateway, gw, 4);
        memcpy(nif->static_gateway, gw, 4);
    }
    nif->is_up = true;

    spinlock64_release_irqrestore(&s_netif_lock, flags);

    serial64_printf("[NETIF] Added interface '%s' (IP: %u.%u.%u.%u, Mask: %u.%u.%u.%u, GW: %u.%u.%u.%u, MAC: %02x:%02x:%02x:%02x:%02x:%02x)\n",
                    nif->name,
                    nif->ip_addr[0], nif->ip_addr[1], nif->ip_addr[2], nif->ip_addr[3],
                    nif->netmask[0], nif->netmask[1], nif->netmask[2], nif->netmask[3],
                    nif->gateway[0], nif->gateway[1], nif->gateway[2], nif->gateway[3],
                    dev->mac_addr[0], dev->mac_addr[1], dev->mac_addr[2],
                    dev->mac_addr[3], dev->mac_addr[4], dev->mac_addr[5]);

    return nif;
}

netif_t* netif_get_by_name(const char* name) {
    if (!name) return NULL;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    for (uint32_t i = 0; i < s_interface_count; i++) {
        if (strcmp(s_interfaces[i].name, name) == 0) {
            netif_t* nif = &s_interfaces[i];
            spinlock64_release_irqrestore(&s_netif_lock, flags);
            return nif;
        }
    }
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return NULL;
}

netif_t* netif_get_by_device(net_device_t* dev) {
    if (!dev) return NULL;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    for (uint32_t i = 0; i < s_interface_count; i++) {
        if (s_interfaces[i].device == dev) {
            netif_t* nif = &s_interfaces[i];
            spinlock64_release_irqrestore(&s_netif_lock, flags);
            return nif;
        }
    }
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return NULL;
}

netif_t* netif_get_default(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    netif_t* nif = (s_interface_count > 0 && s_interfaces[0].is_up) ? &s_interfaces[0] : NULL;
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return nif;
}

int netif_set_ip(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4]) {
    if (!nif) return -1;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    if (ip)   memcpy(nif->ip_addr, ip, 4);
    if (mask) memcpy(nif->netmask, mask, 4);
    if (gw)   memcpy(nif->gateway, gw, 4);
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return 0;
}

int netif_set_up(netif_t* nif, bool up) {
    if (!nif) return -1;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    nif->is_up = up;
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return 0;
}

int netif_apply_dhcp(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4],
                     const uint8_t gw[4], const uint8_t dns[4], const uint8_t server_ip[4],
                     uint32_t lease_sec) {
    if (!nif || !ip) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);

    /* Atomic assignment of all DHCP parameters */
    memcpy(nif->ip_addr, ip, 4);
    if (mask) memcpy(nif->netmask, mask, 4);
    if (gw)   memcpy(nif->gateway, gw, 4);
    if (dns)  memcpy(nif->dns_servers[0], dns, 4);
    if (server_ip) memcpy(nif->dhcp_server, server_ip, 4);

    nif->dhcp_enabled = true;
    nif->dhcp_state = DHCP_STATE_BOUND;
    nif->lease_duration_sec = lease_sec;
    nif->lease_acquired_tick = scheduler64_get_ticks();
    nif->lease_t1_tick = nif->lease_acquired_tick + ((uint64_t)lease_sec / 2) * 100;
    nif->lease_t2_tick = nif->lease_acquired_tick + ((uint64_t)lease_sec * 7 / 8) * 100;
    nif->lease_expire_tick = nif->lease_acquired_tick + ((uint64_t)lease_sec) * 100;

    spinlock64_release_irqrestore(&s_netif_lock, flags);

    serial64_printf("[NETIF] Applied DHCP configuration to '%s':\n", nif->name);
    serial64_printf("        IP: %u.%u.%u.%u, Mask: %u.%u.%u.%u, GW: %u.%u.%u.%u\n",
                    nif->ip_addr[0], nif->ip_addr[1], nif->ip_addr[2], nif->ip_addr[3],
                    nif->netmask[0], nif->netmask[1], nif->netmask[2], nif->netmask[3],
                    nif->gateway[0], nif->gateway[1], nif->gateway[2], nif->gateway[3]);
    if (dns) {
        serial64_printf("        DNS: %u.%u.%u.%u, Lease: %u sec\n",
                        nif->dns_servers[0][0], nif->dns_servers[0][1],
                        nif->dns_servers[0][2], nif->dns_servers[0][3], lease_sec);
    }
    return 0;
}

int netif_apply_static_fallback(netif_t* nif) {
    if (!nif) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);

    /* Atomic restoration of static fallback */
    memcpy(nif->ip_addr, nif->static_ip, 4);
    memcpy(nif->netmask, nif->static_netmask, 4);
    memcpy(nif->gateway, nif->static_gateway, 4);
    memcpy(nif->dns_servers[0], nif->static_dns, 4);

    nif->dhcp_enabled = false;
    nif->dhcp_state = DHCP_STATE_DISABLED;
    nif->lease_duration_sec = 0;
    nif->lease_acquired_tick = 0;
    nif->lease_t1_tick = 0;
    nif->lease_t2_tick = 0;
    nif->lease_expire_tick = 0;

    spinlock64_release_irqrestore(&s_netif_lock, flags);

    serial64_printf("[NETIF] Reverted '%s' to static fallback (IP: %u.%u.%u.%u)\n",
                    nif->name, nif->ip_addr[0], nif->ip_addr[1], nif->ip_addr[2], nif->ip_addr[3]);
    return 0;
}

bool netif_is_local_ip(const uint8_t ip[4]) {
    if (!ip) return false;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    for (uint32_t i = 0; i < s_interface_count; i++) {
        if (s_interfaces[i].is_up && memcmp(s_interfaces[i].ip_addr, ip, 4) == 0) {
            spinlock64_release_irqrestore(&s_netif_lock, flags);
            return true;
        }
    }
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return false;
}

bool netif_is_same_subnet(const netif_t* nif, const uint8_t ip[4]) {
    if (!nif || !ip) return false;
    for (int i = 0; i < 4; i++) {
        if ((nif->ip_addr[i] & nif->netmask[i]) != (ip[i] & nif->netmask[i])) {
            return false;
        }
    }
    return true;
}

void netif_print_all(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    serial64_printf("[NETIF] Active interfaces (%u total):\n", s_interface_count);
    for (uint32_t i = 0; i < s_interface_count; i++) {
        netif_t* n = &s_interfaces[i];
        serial64_printf("  - %s: IP=%u.%u.%u.%u Mask=%u.%u.%u.%u Status=%s\n",
                        n->name,
                        n->ip_addr[0], n->ip_addr[1], n->ip_addr[2], n->ip_addr[3],
                        n->netmask[0], n->netmask[1], n->netmask[2], n->netmask[3],
                        n->is_up ? "UP" : "DOWN");
    }
    spinlock64_release_irqrestore(&s_netif_lock, flags);
}
