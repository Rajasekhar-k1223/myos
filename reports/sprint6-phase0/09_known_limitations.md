# ELSEA OS – Sprint 6 Phase 0: Report 09
# Known Technical Limitations, Scoping & Risk Assessment

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Sprint Focus:** Native Networking Scope & Architectural Boundaries  

---

## 1. Executive Summary

This report establishes the explicit technical boundaries, architectural constraints, and deferred features for Sprint 6 networking development in ELSEA OS.

By formally defining what is within scope versus what is deferred to subsequent sprints, the project eliminates scope creep, minimizes implementation risks, and guarantees deterministic completion.

---

## 2. In-Scope vs Deferred Feature Boundaries

| Network Feature | In-Scope for Sprint 6 | Deferred to Future Sprints | Technical Rationale |
| :--- | :---: | :---: | :--- |
| **Physical Interface Type** | **Wired Ethernet** (e1000 / e1000e) | Wi-Fi (802.11 a/b/g/n/ac/ax/be) | Wi-Fi requires complex 802.11 state machines, WPA2/WPA3 4-way handshakes, regulatory domain checks, and proprietary binary firmware loading. |
| **IP Protocol Version** | **IPv4 (RFC 791)** | IPv6 (RFC 8200) | IPv4 satisfies 100% of local development, QEMU emulation, and standard LAN requirements. Dual-stack complexity deferred. |
| **Transport Protocols** | **TCP (RFC 793)**, **UDP (RFC 768)** | SCTP, DCCP, QUIC | TCP and UDP provide complete foundations for all essential desktop applications and network utilities. |
| **IP Configuration** | **DHCP Client (RFC 2131)**, Static IP | DHCPv6, SLAAC | DHCP DORA is standard across virtual and physical LANs. |
| **DNS Resolution** | **Standard A Records (RFC 1035)** | AAAA, MX, TXT, DNSSEC | IPv4 A record resolution satisfies domain-to-IP lookup. |
| **DMA Protection** | **Software Bounds Clamping** | Hardware IOMMU / VT-d DMAR | Writing VT-d page tables requires dedicated ACPI DMAR parser; scheduled for Sprint 7. |
| **Socket API** | **BSD Stream & Datagram Sockets** | Raw Sockets, Netlink | Stream (TCP) and Datagram (UDP) sockets cover userspace requirements. |
| **Security Layer** | **HTTP/1.1 Client** | Embedded TLS 1.3 / HTTPS | Plaintext HTTP client implemented first; TLS library integration planned as a modular add-on once TCP is stabilized. |
| **Routing Table** | **Single Default Route** | Multi-path / CIDR Routing Daemons | Desktop operates on a single primary network gateway. |

---

## 3. Detailed Architectural Risk Analysis

### 3.1 Kernel Heap Concurrency Gap
- **Risk:** The current kernel heap allocator (`src/arch/x86_64/memory/heap64.c`) does not employ spinlocks. If packet buffers are dynamically allocated or freed inside an interrupt service routine while a userspace process is allocating memory, heap corruption will occur.
- **Mitigation:**
  1. Add a kernel spinlock (`spinlock64_t`) protecting `kmalloc64()` and `kfree64()`.
  2. Implement a dedicated, pre-allocated static buffer pool for packet descriptors (`net_buf_t`), completely decoupling packet reception from general kernel heap allocations.

### 3.2 Intel VT-d DMAR (DMA Remapping) Absence
- **Risk:** Without VT-d page tables, a misprogrammed or compromised PCI network controller could theoretically write to physical addresses outside its allocated buffers.
- **Mitigation:** Strict driver-level bounds checking, contiguous physical page validation via `dma64_alloc()`, and 32-bit physical address clamping (`DMA_MAX_32BIT_ADDR`).

### 3.3 TCP Concurrency & Timer Management
- **Risk:** TCP requires timers for retransmission (RTO), connection keep-alive, and `TIME_WAIT` state expiration. Inefficient timer tracking could introduce jitter into the 100 Hz preemptive scheduler.
- **Mitigation:** Centralized timer tick callback in `scheduler64_tick()` checking an aggregated delta-list of active TCP sockets once per second rather than per tick.
