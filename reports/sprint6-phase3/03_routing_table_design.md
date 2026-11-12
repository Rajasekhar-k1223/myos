# ELSEA OS — Sprint 6 Phase 3: Report 03
# IPv4 Routing Engine, Subnet Evaluation & Next-Hop Selection

## 1. Executive Summary

ELSEA OS implements a deterministic Layer 3 routing engine tailored for single-interface edge operation with standard default gateway routing. The engine determines whether a destination IP address resides on the local broadcast domain or requires routing through the upstream gateway.

---

## 2. Routing Decision Architecture

### 2.1 Interface Configuration
The primary interface `eth0` is configured with:
- **IP Address**: `10.0.2.15`
- **Subnet Mask**: `255.255.255.0` (`/24`)
- **Default Gateway**: `10.0.2.2` (QEMU Virtual Router)

### 2.2 Subnet Mask Matching Algorithm
In `src/arch/x86_64/net/netif64.c`, `netif_is_same_subnet()` evaluates whether a target destination belongs to the local network:

```c
bool netif_is_same_subnet(const netif_t* nif, const uint8_t ip[4]) {
    if (!nif || !ip) return false;

    for (int i = 0; i < 4; i++) {
        if ((nif->ip_addr[i] & nif->netmask[i]) != (ip[i] & nif->netmask[i])) {
            return false;
        }
    }
    return true;
}
```

### 2.3 Routing State Diagram

```
                 +-----------------------+
                 | Outbound IPv4 Packet  |
                 | Destination: Dst_IP   |
                 +-----------+-----------+
                             |
                             v
                 /-----------------------\
                <  Dst_IP == Local IP?    >
                 \-----------------------/
                        /          \
                  YES  /            \  NO
                      v              v
           +--------------+   /-----------------------\
           | Loopback     |  <  Same Subnet (10.0.2)?  >
           | Deliver to   |   \-----------------------/
           | ipv4_receive |          /          \
           +--------------+    YES  /            \  NO
                                   v              v
                        +---------------+  +------------------+
                        | Next-Hop:     |  | Next-Hop:        |
                        | Direct Dst_IP |  | Gateway 10.0.2.2 |
                        +-------+-------+  +--------+---------+
                                |                   |
                                +---------+---------+
                                          |
                                          v
                               +--------------------+
                               | Query ARP Cache    |
                               | arp64_resolve()    |
                               +--------------------+
```

---

## 3. In-Kernel Routing Validation

The routing decision engine was tested during boot (`ipv4_test()`, Subtest 6):
1. Target `10.0.2.50`:
   - `10.0.2.50 & 255.255.255.0` = `10.0.2.0`
   - `10.0.2.15 & 255.255.255.0` = `10.0.2.0`
   - Evaluation: `netif_is_same_subnet()` returns `true`. Direct ARP resolution is selected.
2. Target `8.8.8.8`:
   - `8.8.8.8 & 255.255.255.0` = `8.8.8.0`
   - `10.0.2.15 & 255.255.255.0` = `10.0.2.0`
   - Evaluation: `netif_is_same_subnet()` returns `false`. Default gateway `10.0.2.2` is selected as next-hop target for ARP resolution.

Both evaluations passed with 100% precision.
