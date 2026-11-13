# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Report 17: Known Limitations & Residual Weaknesses

### 1. Documented Limitations
While Sprint 6 Phase 9 substantially hardens the ELSEA OS networking subsystem, several known limitations remain in accordance with project scoping rules:

1. **Absence of TLS / HTTPS Transport Layer Security**:
   - The native socket API and TCP engine transmit plaintext data.
   - Applications requiring encrypted transport (such as HTTPS or SSH) cannot safely run on hostile networks without an application-level TLS engine (planned for Sprint 7).
2. **Fixed Capacity Limits (32 Sockets, 16 TCBs)**:
   - To guarantee zero heap reallocations and prevent unbounded kernel memory consumption, socket tables and TCB tables are statically bounded.
   - High-concurrency server workloads exceeding 16 simultaneous TCP streams will reject new connections with `-ENOMEM` or dropped SYNs.
3. **IPv4 Only (No IPv6 Support)**:
   - The protocol engine only supports IPv4. Dual-stack IPv6 and SLAAC are not currently implemented.
4. **Single Interface Support (`eth0`)**:
   - The network manager and kernel routing engine currently assume a single primary Ethernet interface (`eth0`). Multiple simultaneous physical NICs or multi-homed routing policies are not supported.
5. **No IPsec or Packet Filtering (Firewall) Subsystem**:
   - The kernel lacks stateful firewalling (`iptables` / `nftables` analogue). Ingress traffic on bound open ports is accepted without configurable packet filter rule chains.
6. **Dropping of Fragmented Packets**:
   - As an intentional security mitigation against reassembly attacks, fragmented IPv4 packets are dropped. Networks with Path MTU smaller than standard frame sizes may experience packet loss unless MTU is tuned.
