# ELSEA OS — Sprint 6 Phase 3: Report 01
# IPv4 Protocol Engine Architecture & RFC 791 Compliance

## 1. Executive Summary

This report documents the native x86-64 Internet Protocol Version 4 (IPv4) engine implemented for ELSEA OS in Sprint 6 Phase 3. The IPv4 layer serves as the Network Layer (OSI Layer 3) foundation, operating directly on top of the native Ethernet Layer 2 framing and RFC 826 ARP engines established in Sprint 6 Phase 2.

The implementation strictly complies with RFC 791 specifications for packet format, header validation, boundary constraints, and error discarding.

---

## 2. IPv4 Header Architecture

The IPv4 header is declared in `src/arch/x86_64/net/ipv4_64.h` as a packed structure with an exact 20-byte base size:

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t  version_ihl;   /* Version (4 bits) + Internet Header Length (4 bits) */
    uint8_t  tos;           /* Type of Service / DSCP + ECN */
    uint16_t total_length;  /* Entire packet length including header and data (big-endian) */
    uint16_t identification;/* Packet ID for fragmentation/reassembly */
    uint16_t flags_offset;  /* Flags (3 bits) + Fragment Offset (13 bits) */
    uint8_t  ttl;           /* Time to Live */
    uint8_t  protocol;      /* L4 Protocol (1=ICMP, 6=TCP, 17=UDP) */
    uint16_t header_checksum;/* 16-bit one's complement Internet checksum */
    uint8_t  src_ip[4];     /* Source IPv4 Address */
    uint8_t  dst_ip[4];     /* Destination IPv4 Address */
} ipv4_header_t;
#pragma pack(pop)
```

### 2.1 Field Semantics
- `version_ihl`: High 4 bits represent the IP Version (`0x4` for IPv4). Low 4 bits represent the header length in 32-bit dwords (`5` corresponds to 20 bytes).
- `tos`: Initialized to `0x00` (routine precedence, standard delay/throughput/reliability).
- `total_length`: Expressed in network byte order (big-endian). Must satisfy $20 \le \text{total\_length} \le 1500$.
- `identification`: Monotonically incremented 16-bit sequence number per transmitted packet.
- `flags_offset`: Contains the Don't Fragment (`0x4000`) flag, More Fragments (`0x2000`) flag, and the 13-bit fragment offset.
- `ttl`: Default initialized to 64 hops for transmitted packets. Packets received with `ttl == 0` are immediately dropped.
- `protocol`: Identifies the payload handler (`IPV4_PROTO_ICMP = 1`, `IPV4_PROTO_TCP = 6`, `IPV4_PROTO_UDP = 17`).
- `header_checksum`: Covers the 20-byte IP header only; payload data is protected by Layer 4 checksums.
- `src_ip` / `dst_ip`: Standard 4-octet dotted-decimal IPv4 addresses.

---

## 3. Ingress Packet Validation Pipeline

When an Ethernet frame with EtherType `0x0800` (`ETHERTYPE_IPV4`) is passed to `ipv4_receive(dev, payload, len)` in `src/arch/x86_64/net/ipv4_64.c`, the packet undergoes eight mandatory verification gates in sequence:

1. **Minimum Buffer Length Gate**:
   Verifies that the buffer length $\ge 20$ bytes (`sizeof(ipv4_header_t)`). Dropped as malformed if under-length.
2. **IP Version Verification**:
   Extracts `version = (hdr->version_ihl >> 4)`. If `version != 4`, increments `rx_bad_version` and drops the frame.
3. **Internet Header Length (IHL) Bounds**:
   Calculates `ihl = (hdr->version_ihl & 0x0F) * 4`. Drops with `rx_bad_length` if $ihl < 20$ or $ihl > len$.
4. **Total Length Consistency Check**:
   Validates $ihl \le total\_len \le len$. Truncated or over-reported packets are dropped with `rx_bad_length`.
5. **RFC 791 Header Checksum Validation**:
   Computes the 16-bit one's complement sum over the $ihl$ header bytes. If the result is non-zero, increments `rx_bad_checksum` and drops the packet.
6. **Time to Live (TTL) Expiration Check**:
   Rejects packets where `hdr->ttl == 0` with `rx_bad_ttl`.
7. **Fragmentation Rejection Check**:
   Evaluates More Fragments (`MF`) flag and non-zero Fragment Offset. Increments `rx_fragments_dropped` if fragmented.
8. **Destination Address Filtering**:
   Verifies if the packet is addressed to our local IP (`10.0.2.15`) or to the universal broadcast (`255.255.255.255`). Foreign unicast destinations are safely discarded with `rx_bad_dest`.

---

## 4. Transmission Pipeline

Outbound transmission is mediated by `ipv4_send()`:
```c
int ipv4_send(net_device_t* dev, const uint8_t dst_ip[4],
              uint8_t protocol, const void* payload, size_t payload_len);
```

The transmission steps:
1. **MTU Limit Assertion**: Verifies that $20 + payload\_len \le 1500$. Oversized requests are rejected with code `-1`.
2. **Loopback Interception**: If `dst_ip` matches `netif_is_local_ip(dst_ip)`, the fully constructed IP packet is routed directly to `ipv4_receive()` internally, bypassing physical device queues.
3. **Next-Hop Subnet & Routing Decision**:
   - If `netif_is_same_subnet(nif, dst_ip)` is true, next hop is `dst_ip`.
   - If false, next hop is `nif->gateway_ip` (`10.0.2.2`).
4. **Hardware Address Resolution**: Calls `arp64_resolve(dev, next_hop_ip, dst_mac)`. If unresolved, an ARP Request is automatically dispatched and `-1` is returned.
5. **Frame Encapsulation**: Passes the IP datagram to `ethernet64_send()` with EtherType `0x0800`.
