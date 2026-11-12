# Sprint 6 Phase 4: Network Interface DHCP Integration & Static Fallback

## 1. Extended Interface Structure (`netif_t`)

The unified network interface structure in `src/arch/x86_64/net/netif64.h` was augmented with dedicated DHCP configuration fields:

```c
typedef struct netif {
    char            name[16];
    net_device_t*   dev;
    uint8_t         mac_addr[6];
    uint8_t         ip_addr[4];
    uint8_t         netmask[4];
    uint8_t         gateway[4];
    bool            is_up;
    bool            is_default;

    /* DHCPv4 State and Configuration */
    bool            dhcp_enabled;
    uint8_t         dhcp_state;
    uint8_t         dhcp_server_ip[4];
    uint8_t         dns_servers[2][4];
    uint32_t        lease_duration_sec;
    uint64_t        lease_acquired_tick;
    uint64_t        lease_t1_tick;
    uint64_t        lease_t2_tick;
    uint64_t        lease_expires_tick;

    /* Static Fallback Configuration */
    uint8_t         static_ip[4];
    uint8_t         static_netmask[4];
    uint8_t         static_gateway[4];

    struct netif*   next;
} netif_t;
```

## 2. Atomic Configuration Application

Network parameters must be committed atomically to prevent transient states where an interface holds a new IP with an old subnet mask:

```c
int netif_apply_dhcp(netif_t* nif, const uint8_t ip[4], const uint8_t mask[4],
                     const uint8_t gw[4], const uint8_t dns[4],
                     const uint8_t srv[4], uint32_t lease_sec);
```

### Execution Flow:
1. Acquires `s_netif_lock` with `spinlock64_acquire_irqsave()`.
2. Copies assigned parameters into `nif->ip_addr`, `nif->netmask`, `nif->gateway`, `nif->dns_servers[0]`, and `nif->dhcp_server_ip`.
3. Computes $T_1$, $T_2$, and expiration ticks.
4. Sets `nif->dhcp_enabled = true` and `nif->dhcp_state = DHCP_STATE_BOUND`.
5. Releases `s_netif_lock` and emits serial confirmation banner.

## 3. Deterministic Static Fallback

If DHCP discovery times out, encounters repeated server NAKs, or the lease expires without renewal:
- `netif_apply_static_fallback(nif)` is called.
- Restores `static_ip` (`10.0.2.15`), `static_netmask` (`255.255.255.0`), and `static_gateway` (`10.0.2.2`).
- Resets `dhcp_enabled = false` and `dhcp_state = DHCP_STATE_DISABLED`.
- Guarantees zero regression to system connectivity.
