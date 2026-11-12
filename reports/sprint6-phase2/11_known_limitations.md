# ELSEA OS — Sprint 6 Phase 2: Report 11
# Known Limitations & Sprint 6 Phase 3 Roadmap

## 1. Scope Boundaries for Sprint 6 Phase 2

Sprint 6 Phase 2 focused exclusively on:
1. Native Ethernet Layer 2 framing and demultiplexing.
2. RFC 826 Address Resolution Protocol (ARP) request/reply state machine.
3. Bounded static ARP cache table with LRU eviction and TTL expiration.
4. Interface configuration abstraction (`netif64`).

Higher-level protocol layers, network utilities, and transport protocols were deliberately deferred according to the Sprint 6 architectural plan.

---

## 2. Identified Limitations

### 2.1 IPv4 Packet Routing & Protocol Stack (Sprint 6 Phase 3 Scope)
- **IPv4 Framing**: The Ethernet layer currently recognizes EtherType `0x0800` (IPv4) and logs/counts it, but packet header parsing, IPv4 checksum calculation, and IP routing tables are deferred to **Phase 3**.
- **ICMP / Ping**: Echo Request (`Type 8`) and Echo Reply (`Type 0`) handlers are not yet implemented. Live ping replies will be certified in **Phase 3**.

### 2.2 Transport Layer & Sockets (Sprint 6 Phase 4 & 5 Scope)
- **UDP / TCP**: Connection-oriented state machines and datagram handling are scheduled for **Phase 4**.
- **BSD Socket ABI**: Userspace system calls (`sys_socket`, `sys_bind`, `sys_connect`, `sys_sendto`, `sys_recvfrom`) will be implemented in **Phase 5**.

### 2.3 Single-Subnet / Direct-Link Resolution
- The ARP engine currently handles direct-link ARP resolution within the local subnet (`10.0.2.0/24`). Gateway routing for non-local destination IPs (forwarding IP packets to the gateway MAC) will be linked into the IPv4 egress router in **Phase 3**.

### 2.4 Unauthenticated Layer 2 Domain
- Per RFC 826 specifications, ARP requests and replies carry no cryptographic signatures. While spoofed broadcast/multicast packets and invalid IP formats are safely rejected, spoofing attacks from compromised nodes on the same physical link cannot be prevented at Layer 2 without 802.1X or static entries.

---

## 3. Readiness for Sprint 6 Phase 3

All Layer 2 prerequisites for **Sprint 6 Phase 3: Native IPv4 Protocol Engine & ICMP Ping Subsystem** are fully satisfied:
1. Bidirectional Ethernet frame transmission and reception certified on the wire.
2. Complete RFC 826 ARP protocol engine operational with live gateway resolution.
3. Fast $O(1)$ IP-to-MAC resolution API (`arp64_resolve()`).
4. Thread-safe bounded ARP cache table with zero memory leaks.
