#include "netif64.h"
#include "dns64.h"
#include "dhcp64.h"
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

    if (dns) {
        dns64_set_server(dns, NULL);
    }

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

    dns64_set_server(nif->static_dns, NULL);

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

int netif_validate_ipv4(const uint8_t ip[4], const uint8_t mask[4], const uint8_t gw[4], const uint8_t dns1[4]) {
    /* 1. IP validation */
    if (!ip) return -1;
    /* Disallow 0.0.0.0 and 255.255.255.255 */
    if (ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) return -1;
    if (ip[0] == 255 && ip[1] == 255 && ip[2] == 255 && ip[3] == 255) return -1;
    /* Disallow loopback (127.0.0.0/8) */
    if (ip[0] == 127) return -1;
    /* Disallow multicast (224.0.0.0 - 239.255.255.255) */
    if (ip[0] >= 224 && ip[0] <= 239) return -1;
    /* Disallow Class E (240.0.0.0 - 255.255.255.255) */
    if (ip[0] >= 240) return -1;

    /* 2. Netmask validation: must be contiguous prefix /8 to /30 */
    if (!mask) return -1;
    uint32_t m = ((uint32_t)mask[0] << 24) | ((uint32_t)mask[1] << 16) | ((uint32_t)mask[2] << 8) | (uint32_t)mask[3];
    if (m == 0) return -1;
    uint32_t inverted = ~m;
    if ((inverted & (inverted + 1)) != 0) return -1; /* Non-contiguous bits */
    int prefix = 0;
    for (int i = 31; i >= 0; i--) {
        if (m & (1U << i)) prefix++;
        else break;
    }
    if (prefix < 8 || prefix > 30) return -1;

    /* Host cannot be network address or broadcast address */
    uint32_t ip32 = ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | (uint32_t)ip[3];
    if ((ip32 & ~m) == 0) return -1; /* Subnet ID */
    if ((ip32 & ~m) == inverted) return -1; /* Subnet Broadcast */

    /* 3. Gateway validation (if specified) */
    if (gw && (gw[0] != 0 || gw[1] != 0 || gw[2] != 0 || gw[3] != 0)) {
        if (gw[0] == 127 || gw[0] >= 224) return -1;
        uint32_t gw32 = ((uint32_t)gw[0] << 24) | ((uint32_t)gw[1] << 16) | ((uint32_t)gw[2] << 8) | (uint32_t)gw[3];
        if ((gw32 & m) != (ip32 & m)) return -1; /* Must be in same subnet */
        if (gw32 == ip32) return -1; /* Cannot be own IP */
        if ((gw32 & ~m) == 0 || (gw32 & ~m) == inverted) return -1;
    }

    /* 4. Primary DNS validation (if specified) */
    if (dns1) {
        if (dns1[0] == 0 || dns1[0] == 127 || dns1[0] >= 224) return -1;
        if (dns1[0] == 255 && dns1[1] == 255 && dns1[2] == 255 && dns1[3] == 255) return -1;
    }

    return 0;
}

int netif_apply_static(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4],
                       const uint8_t gw[4], const uint8_t dns1[4], const uint8_t dns2[4]) {
    if (!nif) return -1;
    if (netif_validate_ipv4(ip, mask, gw, dns1) != 0) {
        return -22; /* -EINVAL */
    }

    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);

    /* Atomic apply */
    memcpy(nif->ip_addr, ip, 4);
    memcpy(nif->netmask, mask, 4);
    if (gw) memcpy(nif->gateway, gw, 4);
    else memset(nif->gateway, 0, 4);

    if (dns1) memcpy(nif->dns_servers[0], dns1, 4);
    else memset(nif->dns_servers[0], 0, 4);

    if (dns2) memcpy(nif->dns_servers[1], dns2, 4);
    else memset(nif->dns_servers[1], 0, 4);

    nif->dhcp_enabled = false;
    nif->dhcp_state = DHCP_STATE_DISABLED;

    spinlock64_release_irqrestore(&s_netif_lock, flags);

    /* Sync DNS subsystem after releasing netif lock (dns64_set_server queries netif) */
    dns64_set_server(dns1, dns2);

    serial64_printf("[NETIF] Applied static configuration on '%s': IP %u.%u.%u.%u, Mask %u.%u.%u.%u, GW %u.%u.%u.%u\n",
                    nif->name, ip[0], ip[1], ip[2], ip[3],
                    mask[0], mask[1], mask[2], mask[3],
                    gw ? gw[0] : 0, gw ? gw[1] : 0, gw ? gw[2] : 0, gw ? gw[3] : 0);

    return 0;
}

int netif_set_dns(netif_t* nif, const uint8_t dns1[4], const uint8_t dns2[4]) {
    if (!nif) return -1;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    if (dns1) memcpy(nif->dns_servers[0], dns1, 4);
    if (dns2) memcpy(nif->dns_servers[1], dns2, 4);
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    dns64_set_server(dns1, dns2);
    return 0;
}

int netif_set_link(netif_t* nif, bool link_up) {
    if (!nif) return -1;
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    nif->is_up = link_up;
    if (nif->device) {
        nif->device->link_up = link_up;
    }
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    serial64_printf("[NETIF] Interface '%s' link state changed to %s\n",
                    nif->name, link_up ? "UP" : "DOWN");
    return 0;
}

int netif_renew_dhcp(netif_t* nif) {
    if (!nif || !nif->device) return -1;
    serial64_printf("[NETIF] Renewing DHCP lease on '%s'...\n", nif->name);
    uint64_t flags = spinlock64_acquire_irqsave(&s_netif_lock);
    nif->dhcp_enabled = true;
    nif->dhcp_state = DHCP_STATE_INIT;
    spinlock64_release_irqrestore(&s_netif_lock, flags);
    return dhcp64_start(nif->device, 4000);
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
