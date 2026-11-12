# ELSEA OS — Sprint 6 Phase 2: Report 06
# Network Interface Configuration Architecture (`netif64`)

## 1. Executive Summary

In Phase 1, `net_device_t` represented a raw hardware device with MAC and MTU properties, but had no concept of Layer 3 IP addressing, subnet masks, or gateways.

Sprint 6 Phase 2 introduces `netif64`, providing a decoupled interface configuration abstraction.

---

## 2. Architecture & Data Structures

Defined in `src/arch/x86_64/net/netif64.h` and `src/arch/x86_64/net/netif64.c`:

```c
#define NETIF_MAX 4
#define NETIF_NAME_MAX 16

typedef struct netif {
    char          name[NETIF_NAME_MAX]; /* e.g. "eth0" */
    net_device_t* device;               /* Underlying hardware controller */
    uint8_t       ip_addr[4];           /* IPv4 address */
    uint8_t       netmask[4];           /* Subnet mask */
    uint8_t       gateway[4];           /* Default gateway */
    bool          is_up;                /* Administrative status */
} netif_t;
```

---

## 3. Interface Lifecycle & API

1. **`netif_init()`**:
   Initializes the interface table (up to 4 interfaces in BSS) guarded by `s_netif_lock`.
2. **`netif_add(name, dev, ip, mask, gw)`**:
   Binds a configured IPv4 network address and default gateway to a physical or virtual `net_device_t`.
3. **`netif_get_by_name(name)` / `netif_get_by_device(dev)`**:
   Provides constant-time lookup by name (`"eth0"`) or by hardware pointer.
4. **`netif_is_local_ip(ip)`**:
   Evaluates whether an IP belongs to any locally configured interface. Used by `arp64_receive()` to determine whether incoming ARP requests require a reply.

---

## 4. Test Environment Parameters (QEMU SLIRP)

During boot in `src/arch/x86_64/kernel/kmain64.c`:
```c
static const uint8_t ip[4]   = {10, 0, 2, 15};
static const uint8_t mask[4] = {255, 255, 255, 0};
static const uint8_t gw[4]   = {10, 0, 2, 2};
netif_add("eth0", eth0_dev, ip, mask, gw);
```

### Serial Boot Evidence:
```text
[NETIF] Initialized network interface subsystem
[NETIF] Added interface 'eth0' (IP: 10.0.2.15, Mask: 255.255.255.0, GW: 10.0.2.2, MAC: 52:54:00:12:34:56)
```

These parameters serve as default configuration for the QEMU test harness. They are kept fully independent of the kernel binary and can be overridden dynamically by future network configuration utilities or DHCP.
