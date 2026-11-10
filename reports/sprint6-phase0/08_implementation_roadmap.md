# ELSEA OS – Sprint 6 Phase 0: Report 08
# Sprint 6 Implementation Roadmap & Phased Execution Plan

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Sprint Focus:** Native Networking Stack & Desktop Network Management  

---

## 1. Phased Implementation Roadmap

Sprint 6 is structured into nine sequential, self-contained phases. Each phase establishes a verified, testable layer of the network stack before subsequent dependent protocols are introduced.

```
+--------------------------------------------------------------------------+
| Phase 1: Native Ethernet Device Abstraction & Intel e1000 Driver         |
| (pci64 binding, BAR0 MMIO, TX/RX descriptor rings, EEPROM MAC, link up)  |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 2: Packet Buffers, Ethernet Framing & ARP Protocol                 |
| (net_buf_t pool, EtherType demux, ARP cache, ARP Request/Reply)          |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 3: IPv4 Routing Engine & ICMP Ping                                 |
| (IPv4 header parsing/checksum, gateway routing, ICMP Echo Reply/Client)  |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 4: UDP Datagram Protocol & DHCP Client                             |
| (UDP port demux, DHCP DORA state machine, automatic IP lease)            |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 5: DNS Resolver & Hostname Resolution                              |
| (UDP DNS query engine, A-record parsing, domain-to-IP lookup)            |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 6: TCP Protocol Engine                                             |
| (11-state RFC 793 engine, 3-way handshake, sliding window, retransmit)   |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 7: BSD Socket Abstraction & Syscall Expansion                      |
| (socket, bind, connect, listen, accept, send, recv, FD integration)      |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 8: Native Desktop Network Manager & Top Panel Status               |
| (LVGL v8 GUI window, interfaces, DHCP toggle, ping tool, panel icon)     |
+--------------------------------------------------------------------------+
                                    |
+--------------------------------------------------------------------------+
| Phase 9: Network Security Hardening, Fuzzing & Cleanroom Certification   |
| (Malformed packet fuzzing, SYN flood defense, leak checks, final audit)  |
+--------------------------------------------------------------------------+
```

---

## 2. Phase-by-Phase Technical Breakdown

### Sprint 6 Phase 1: Ethernet Device Abstraction & Intel e1000 Driver
- **Deliverables:** `src/arch/x86_64/drivers/net/net_device.h`, `e1000_64.c / .h`.
- **Milestones:**
  - PCI discovery binds to `0x8086:0x100E`.
  - Enables PCI Bus Mastering.
  - Maps 128 KiB BAR0 uncached MMIO window.
  - Executes software reset (`CTRL.RST`).
  - Reads hardware MAC from EEPROM (`EERD`).
  - Allocates 128 RX descriptors and 64 TX descriptors via `dma64_alloc`.
  - Enables Receiver (`RCTL`) and Transmitter (`TCTL`).
  - Verifies Link Up in `STATUS` register.
- **Verification:** Automated QEMU test asserting controller status and link up.

### Sprint 6 Phase 2: Packet Buffer Pool, Ethernet Framing & ARP
- **Deliverables:** `src/arch/x86_64/net/net_buf.c / .h`, `src/arch/x86_64/net/arp.c / .h`.
- **Milestones:**
  - Pre-allocated 256-buffer pool of contiguous 2048-byte frames.
  - Ethernet frame parser and builder.
  - ARP Cache table (64 entries, 300s TTL).
  - Responds to incoming ARP requests for local IP.
  - Broadcasts ARP requests and queues outbound packets until resolved.
- **Verification:** Capture PCAP showing ARP Request and Reply exchange with QEMU virtual router `10.0.2.2`.

### Sprint 6 Phase 3: IPv4 Routing Engine & ICMP Ping
- **Deliverables:** `src/arch/x86_64/net/ipv4.c / .h`, `src/arch/x86_64/net/icmp.c / .h`.
- **Milestones:**
  - IPv4 header validation and checksum computation.
  - Local subnet vs default gateway routing logic.
  - ICMP Echo Request receiver $\rightarrow$ automatic Echo Reply.
  - Kernel ICMP ping utility with millisecond round-trip calculation.
- **Verification:** Execute `ping 10.0.2.2` in QEMU; assert $0\%$ packet loss and $< 2\text{ ms}$ latency.

### Sprint 6 Phase 4: UDP Protocol & DHCP Client
- **Deliverables:** `src/arch/x86_64/net/udp.c / .h`, `src/arch/x86_64/net/dhcp.c / .h`.
- **Milestones:**
  - UDP checksum and port demultiplexing.
  - DHCP client state machine (`DISCOVER` $\rightarrow$ `OFFER` $\rightarrow$ `REQUEST` $\rightarrow$ `ACK`).
  - Dynamic assignment of IP (`10.0.2.15`), Subnet Mask (`255.255.255.0`), Gateway (`10.0.2.2`), and DNS (`10.0.2.3`).
- **Verification:** Automated DHCP lease acquisition in QEMU.

### Sprint 6 Phase 5: DNS Resolver
- **Deliverables:** `src/arch/x86_64/net/dns.c / .h`.
- **Milestones:**
  - Formats DNS queries over UDP port 53.
  - Encodes label-based domain names.
  - Parses incoming `A` record answers.
- **Verification:** Resolve hostnames via QEMU DNS relay (`10.0.2.3`).

### Sprint 6 Phase 6: TCP Protocol Engine
- **Deliverables:** `src/arch/x86_64/net/tcp.c / .h`.
- **Milestones:**
  - Implements 11 standard RFC 793 states.
  - 3-way handshake (`SYN` $\rightarrow$ `SYN-ACK` $\rightarrow$ `ACK`).
  - Sliding window flow control.
  - Sequence and acknowledgement numbering.
  - Adaptive retransmission timer (RTO).
  - Clean connection teardown (`FIN` $\rightarrow$ `ACK` $\rightarrow$ `TIME_WAIT`).
- **Verification:** Connect to host-side TCP echo server; transmit 64 KiB test stream; verify checksum and order.

### Sprint 6 Phase 7: BSD Sockets & System Call Interface
- **Deliverables:** `src/arch/x86_64/net/socket.c / .h`, update `syscall64.c / .h`.
- **Milestones:**
  - Integrates `net_socket_t` into process file descriptor table.
  - Implements syscalls 24 through 30 (`socket`, `bind`, `connect`, `listen`, `accept`, `send`, `recv`).
  - Non-blocking and blocking I/O support with scheduler sleep integration.
- **Verification:** Ring 3 userspace network test binary opens socket and downloads HTTP payload.

### Sprint 6 Phase 8: Native Desktop Network Manager & Panel Status
- **Deliverables:** `src/user64/gui/netman64.c`, update `desktop64.c`.
- **Milestones:**
  - Network Manager window with Status, Config, Diagnostics, and Logs tabs.
  - Top panel network indicator showing link state and IP.
  - Terminal `ping` command utility.
- **Verification:** Interactive desktop testing; pinging from GUI; toggling DHCP.

### Sprint 6 Phase 9: Security Hardening & Certification
- **Deliverables:** `reports/sprint6-phase9/`, regression suites.
- **Milestones:**
  - Packet injection fuzzing (malformed lengths, invalid checksums, overlapping fragments).
  - SYN flood stress testing.
  - Buffer leak audit over 100,000 packets.
  - Final Sprint 6 cleanroom certification.

---

## 3. Prerequisite Kernel Hardening Tasks (Before Phase 1)

Prior to initiating Phase 1, the following kernel modification is required:
- **Spinlock Protection on Kernel Heap:** Add `spinlock64_t` locking inside `kmalloc64()` and `kfree64()` (`src/arch/x86_64/memory/heap64.c`) to ensure reentrant safety between ISR packet allocations and userspace heap calls.
