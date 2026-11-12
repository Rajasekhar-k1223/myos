# ELSEA OS — Sprint 6 Phase 2: Report 04
# RFC 826 ARP Protocol Engine Implementation

## 1. Executive Summary

This report documents the design, packet layout, and state machine of the native Address Resolution Protocol (ARP) engine implemented in `src/arch/x86_64/net/arp64.h` and `src/arch/x86_64/net/arp64.c` according to **RFC 826**.

The ARP protocol engine translates Layer 3 IPv4 addresses into Layer 2 physical Ethernet MAC addresses.

---

## 2. ARP Packet Structure

The ARP packet format for Ethernet and IPv4 is 28 bytes:

```c
#define ARP_HTYPE_ETHERNET 1
#define ARP_PTYPE_IPV4     0x0800
#define ARP_HLEN_ETHERNET  6
#define ARP_PLEN_IPV4      4

#define ARP_OP_REQUEST     1
#define ARP_OP_REPLY       2

#pragma pack(push, 1)
typedef struct {
    uint16_t htype;    /* Hardware type: 1 for Ethernet */
    uint16_t ptype;    /* Protocol type: 0x0800 for IPv4 */
    uint8_t  hlen;     /* Hardware address length: 6 */
    uint8_t  plen;     /* Protocol address length: 4 */
    uint16_t oper;     /* Operation: 1 = Request, 2 = Reply */
    uint8_t  sha[6];   /* Sender Hardware Address (MAC) */
    uint8_t  spa[4];   /* Sender Protocol Address (IPv4) */
    uint8_t  tha[6];   /* Target Hardware Address (MAC) */
    uint8_t  tpa[4];   /* Target Protocol Address (IPv4) */
} arp_packet_t;
#pragma pack(pop)
```

Total size inside an Ethernet frame: 14 (Ethernet header) + 28 (ARP) = 42 bytes (padded to 60 bytes on physical wire).

---

## 3. Protocol Operations

### 3.1 Outbound ARP Request (`arp64_send_request`)
When the kernel needs the MAC address of an IPv4 destination (e.g. Gateway `10.0.2.2`):
1. Looks up the local interface associated with the network device (`netif_get_by_device()`).
2. Populates `arp_packet_t`:
   - `htype = htons(1)`
   - `ptype = htons(0x0800)`
   - `hlen = 6`, `plen = 4`
   - `oper = htons(ARP_OP_REQUEST)` (1)
   - `sha = dev->mac_addr` (ELSEA OS MAC `52:54:00:12:34:56`)
   - `spa = nif->ip_addr` (`10.0.2.15`)
   - `tha = 00:00:00:00:00:00`
   - `tpa = target_ip` (`10.0.2.2`)
3. Records entry in ARP cache as `ARP_STATE_PENDING` with retry counter and timeout.
4. Broadcasts Ethernet frame via `ethernet64_send(dev, BCAST_MAC, ETHERTYPE_ARP, &req, sizeof(req))`.
5. Increments `requests_sent`.

### 3.2 Inbound ARP Request & Response
When a remote host transmits an ARP request querying `"Who has 10.0.2.15?"`:
1. `arp64_receive()` parses the packet and checks `oper == ARP_OP_REQUEST`.
2. Inspects `pkt->tpa`: compares against local interface addresses using `netif_is_local_ip(pkt->tpa)`.
3. If `tpa` does **NOT** match local IP:
   - Packet is safely ignored without response (RFC 826 compliance).
4. If `tpa` matches local IP:
   - Records sender into ARP cache (`arp64_cache_insert(pkt->spa, pkt->sha, ARP_STATE_RESOLVED)`).
   - Generates unicast ARP reply:
     - `oper = htons(ARP_OP_REPLY)` (2)
     - `sha = dev->mac_addr`
     - `spa = local_ip` (`10.0.2.15`)
     - `tha = pkt->sha`
     - `tpa = pkt->spa`
   - Transmits unicast reply via `ethernet64_send(dev, pkt->sha, ETHERTYPE_ARP, &reply, sizeof(reply))`.
   - Increments `replies_sent`.

### 3.3 Inbound ARP Reply Processing
When an ARP reply arrives (e.g. from QEMU Gateway `10.0.2.2`):
1. Verifies `oper == ARP_OP_REPLY`.
2. Validates sender address fields.
3. Inserts / updates the mapping into the ARP cache:
   `arp64_cache_insert(pkt->spa, pkt->sha, ARP_STATE_RESOLVED, ARP_DEFAULT_TTL_TICKS)`.
4. Transitions state from `PENDING` to `RESOLVED`.
5. Increments `replies_recv`.

---

## 4. In-Kernel Verification Evidence

During boot, `arp64_test()` validated all request/reply paths:
- Subtest 6: Native ARP request generated and transmitted: **PASS**.
- Subtest 7: Live gateway ARP resolution from SLIRP: **PASS** (`10.0.2.2` resolved to `52:55:0a:00:02:02`).
- Subtest 8: Query for local IP generated unicast reply: **PASS**.
