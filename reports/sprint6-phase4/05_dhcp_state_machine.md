# Sprint 6 Phase 4: DHCPv4 Client State Machine Design

## 1. RFC 2131 State Machine Hierarchy

The client implements the complete 6-state lifecycle specified in RFC 2131:

```
               +-------------+
               |    INIT     |
               +------+------+
                      | Send DHCPDISCOVER
                      v
               +-------------+
               |  SELECTING  |
               +------+------+
                      | Receive DHCPOFFER, Send DHCPREQUEST
                      v
               +-------------+
               | REQUESTING  |
               +------+------+
                      | Receive DHCPACK
                      v
               +-------------+
        +----->|    BOUND    |
        |      +------+------+
        |             | T1 Timer Expires, Send unicast DHCPREQUEST
        |             v
        |      +-------------+
        +------|  RENEWING   |
        | ACK  +------+------+
        |             | T2 Timer Expires, Send broadcast DHCPREQUEST
        |             v
        |      +-------------+
        +------|  REBINDING  |
          ACK  +------+------+
                      | Lease Expires
                      v
               +-------------+
               |    INIT     | (Static Fallback applied)
               +-------------+
```

## 2. Transition Mechanics

### 2.1 INIT -> SELECTING
- Client assigns a unique 32-bit Transaction ID (`xid`) generated from hardware MAC and high-resolution timer ticks.
- Client broadcasts a `DHCPDISCOVER` packet to `255.255.255.255:67` with source IP `0.0.0.0` and hardware MAC populated in `chaddr`.
- Client enters `DHCP_STATE_SELECTING` and arms the response timeout timer.

### 2.2 SELECTING -> REQUESTING
- Server replies with `DHCPOFFER` containing offered IP (`yiaddr`), server ID (Option 54), subnet mask (Option 1), router (Option 3), and lease duration (Option 51).
- Client verifies transaction ID (`ntohl(pkt->xid) == s_dhcp_xid`) and hardware MAC (`memcmp(pkt->chaddr, dev->mac_addr, 6) == 0`).
- Client builds `DHCPREQUEST` specifying Option 50 (`Requested IP`) and Option 54 (`Server Identifier`), transitions to `DHCP_STATE_REQUESTING`, and emits the request.

### 2.3 REQUESTING -> BOUND
- Server acknowledges with `DHCPACK`.
- Client receives ACK, verifies matching XID and MAC, and invokes `netif_apply_dhcp()` to atomically commit the lease parameters to the interface.
- State transitions to `DHCP_STATE_BOUND`.

### 2.4 NAK Handling & Failure Recovery
- If the server transmits `DHCPNAK`, or if the selection timeout expires after retries, the client resets to `DHCP_STATE_INIT`, increments `s_dhcp_stats.naks_recv` or `timeouts`, and calls `netif_apply_static_fallback()` to preserve network connectivity.
