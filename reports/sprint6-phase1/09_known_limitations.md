# ELSEA OS — Sprint 6 Phase 1: Report 09
# Known Limitations & Planned Enhancements

## 1. Scope Boundaries for Sprint 6 Phase 1

Sprint 6 Phase 1 explicitly focused on establishing the **kernel networking foundation, concurrency synchronization, DMA buffer management, and native Intel e1000 driver**. Higher-level protocols, network daemons, and graphical user interfaces were intentionally deferred to subsequent sprint phases.

---

## 2. Identified Limitations

### 2.1 Higher-Level Protocols Not Implemented (Phase 2 & 3 Scope)
- **ARP Table / Resolution**: While synthetic ARP frame transmission and raw packet reception are functional, an automatic ARP table with dynamic request caching and MAC resolution is deferred to **Sprint 6 Phase 2**.
- **IPv4 Protocol Stack**: Packet framing currently operates at Layer 2 (Ethernet). IPv4 header parsing, fragmentation, and checksum offloading are scheduled for **Sprint 6 Phase 2**.
- **ICMP / Ping**: Echo request and reply handlers are planned for **Sprint 6 Phase 2**.
- **Transport Layer (UDP / TCP)**: Connection-oriented TCP state machines, sliding windows, and UDP sockets will be implemented in **Sprint 6 Phase 3**.
- **DHCP & DNS**: Dynamic host configuration and domain name resolution are slated for **Sprint 6 Phase 4**.

### 2.2 Interrupt vs. Polling Mode
- **Current Mode**: The driver currently operates via bounded polling (`e1000_poll_rx()`) driven by the APIC timer scheduler tick (100 Hz).
- **Hard Interrupts**: While the interrupt mask registers (`IMS`, `IMC`) and ICR registers are mapped, hardware MSI / MSI-X / IOAPIC routing for e1000 interrupts remains disabled. This avoids interrupt storms during early boot development. Interrupt-driven RX processing with bottom-half deferred work dispatch is planned for optimization in **Phase 2**.

### 2.3 Single Interface Limitation
- While the `net_device` registry supports up to 8 interfaces, only one physical/emulated controller (`eth0`) is currently activated. Multi-homing and secondary interfaces (e.g. VirtIO-Net or Wi-Fi) will be added in future sprints.

### 2.4 Lack of Userspace Socket API
- Ring 3 userspace applications currently have no socket system calls (`sys_socket`, `sys_connect`, `sys_sendto`, `sys_recvfrom`). Network communication is confined to Ring 0 kernel services. Userspace POSIX-compatible sockets are scheduled for **Sprint 6 Phase 5**.

### 2.5 Lack of Hardware IOMMU / VT-d Protection
- DMA buffers rely on direct 32-bit physical addresses (< 4 GiB). Protection relies entirely on kernel software checks rather than hardware page translation tables. Hardware IOMMU configuration is planned as an OS-wide hardening milestone.

---

## 3. Transition to Sprint 6 Phase 2

All prerequisites for **Sprint 6 Phase 2: Native ARP, IPv4 & ICMP Network Stack** are satisfied:
1. Thread-safe kernel heap with reentrancy protection.
2. Bounded bottom-half execution queue for protocol decoders.
3. Stable DMA packet buffer pool with zero dynamic allocation latency.
4. Fully functional bidirectional Ethernet transmission and reception verified via PCAP packet captures.
