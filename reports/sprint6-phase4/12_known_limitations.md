# Sprint 6 Phase 4: Subsystem Status & Known Limitations

## 1. Network Subsystem Maturity Status

With the completion of Sprint 6 Phase 4, the ELSEA OS network architecture includes:
- **Layer 2**: Intel 82540EM (e1000) Ethernet driver, RFC 826 ARP protocol engine, Ethernet frame parsing and filtering.
- **Layer 3**: RFC 791 IPv4 protocol engine, subnet-based routing, default gateway resolution, broadcast support, RFC 792 ICMP Echo Request / Reply, native Ping diagnostic utility.
- **Layer 4**: RFC 768 UDP protocol engine, pseudo-header checksum generation and verification, zero-checksum acceptance, port-based demultiplexing to bound endpoints.
- **Application Services**: RFC 2131 / RFC 2132 DHCPv4 client with 4-way DORA handshake, $T_1$/$T_2$ lease timers, and static fallback.

## 2. Intentionally Deferred Subsystems (Future Roadmap)

In accordance with project preservation rules and strict sprint boundaries, the following capabilities remain deferred:
1. **Domain Name System (DNS)**:
   - The DHCP client receives and stores primary and secondary DNS server addresses (e.g. `10.0.2.3`), but the resolver engine (`dns64.c/h`) is scheduled for a future sprint.
2. **Transmission Control Protocol (TCP)**:
   - Connection-oriented streaming, 3-way handshakes, sequence tracking, window management, and congestion control are scheduled for a dedicated TCP phase.
3. **BSD Socket API**:
   - Standard userspace socket syscalls (`socket()`, `connect()`, `bind()`, `sendto()`, `recvfrom()`) remain deferred until transport layer implementations are complete.
4. **Physical Hardware Validation**:
   - Physical Ethernet controller testing on target silicon (Intel Core Ultra 7) will follow after virtualization certification closure.
