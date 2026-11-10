# ELSEA OS – Sprint 6 Phase 0: Report 02
# Modular Native Network Architecture Proposal

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Target Architecture:** x86-64 Native UEFI Long Mode  

---

## 1. Architectural Overview & Layering

The proposed ELSEA OS network subsystem is designed as a modular, layered native protocol stack implemented in pure C, adhering strictly to RFC standards without relying on external third-party kernels or monolithic codebases.

```
+-------------------------------------------------------------------------+
| Layer 7: Userspace Applications                                         |
| Desktop Network Manager (LVGL), Terminal Net Utilities (ping, curl, if) |
+-------------------------------------------------------------------------+
                                    | (Syscalls 24..31)
+-------------------------------------------------------------------------+
| Layer 6: Socket Abstraction & Core Services                             |
| BSD Sockets (net_socket_t), DHCP Client, DNS Resolver, HTTP Client      |
+-------------------------------------------------------------------------+
                                    |
+-------------------------------------------------------------------------+
| Layer 4: Transport Protocols                                            |
| TCP Engine (RFC 793 - Sliding Window), UDP Engine (RFC 768 - Datagrams) |
+-------------------------------------------------------------------------+
                                    |
+-------------------------------------------------------------------------+
| Layer 3: Internet Layer                                                 |
| IPv4 Engine (RFC 791 - Checksum/Routing), ICMP (RFC 792 - Echo Ping)    |
+-------------------------------------------------------------------------+
                                    |
+-------------------------------------------------------------------------+
| Layer 2: Link Layer & Packet Buffer Manager                             |
| Ethernet Demux (EtherType), ARP Engine (RFC 826), net_buf_t Queue       |
+-------------------------------------------------------------------------+
                                    |
+-------------------------------------------------------------------------+
| Layer 1: Hardware Driver & Device Abstraction                           |
| net_device_t Interface, Intel e1000 Driver, DMA RX/TX Ring Descriptors  |
+-------------------------------------------------------------------------+
```

---

## 2. Core Subsystem Components

### 2.1 Ethernet Device Abstraction (`net_device_t`)
Following the proven pattern of `block_device_t`, the network interface abstraction encapsulates hardware-specific controllers behind a standard interface:

```c
typedef enum {
    NET_STATE_DOWN       = 0,
    NET_STATE_STARTING   = 1,
    NET_STATE_UP         = 2,
    NET_STATE_DEGRADED   = 3,
    NET_STATE_FAILED     = 4
} net_device_state_t;

typedef struct net_device net_device_t;

typedef struct {
    int  (*init)(net_device_t* dev);
    int  (*start)(net_device_t* dev);
    int  (*stop)(net_device_t* dev);
    int  (*transmit)(net_device_t* dev, const void* frame, size_t length);
    int  (*get_mac)(net_device_t* dev, uint8_t mac[6]);
    bool (*get_link_status)(net_device_t* dev);
} net_device_ops_t;

struct net_device {
    uint32_t           id;
    char               name[16];          /* e.g. "eth0", "eth1" */
    uint8_t            mac[6];            /* Hardware MAC address */
    uint32_t           mtu;               /* Maximum Transmission Unit (default 1500) */
    net_device_state_t state;
    bool               link_up;

    /* IPv4 Configuration */
    uint32_t           ipv4_addr;         /* Host byte order */
    uint32_t           ipv4_netmask;
    uint32_t           ipv4_gateway;
    uint32_t           dns_server;
    bool               dhcp_enabled;

    /* Telemetry Counters */
    uint64_t           rx_packets;
    uint64_t           tx_packets;
    uint64_t           rx_bytes;
    uint64_t           tx_bytes;
    uint64_t           rx_errors;
    uint64_t           tx_errors;
    uint64_t           rx_dropped;

    const net_device_ops_t* ops;
    void*              driver_data;
};
```

### 2.2 Packet Buffer Subsystem (`net_buf_t`)
To prevent memory fragmentation and ensure high-throughput frame exchange between drivers and protocol layers:
- Fixed-size memory pools allocated via `dma64_alloc()` and `kmalloc64()`.
- Standard MTU buffer capacity: $2048\text{ bytes}$ per packet buffer (providing headroom for 14-byte Ethernet header, 20-byte IP header, 20-byte TCP/UDP header, and 1500-byte payload).
- Metadata includes: `data_ptr`, `length`, `protocol`, `ref_count`, and linked-list pointers for receive/transmit queues.

### 2.3 Receive & Transmit Queues
- **RX Queue:** Double-buffered ring. The hardware DMA drops packets into pre-allocated physical frames; an interrupt wakes the packet consumer, transferring completed buffers to the Link Layer queue.
- **TX Queue:** Lockless circular ring of transmit descriptors. Transmit requests append buffers and update hardware tail registers.

### 2.4 Ethernet Frame Processing & Demux
- Checks destination MAC address: accepts unicast packets matching device MAC, broadcast packets (`FF:FF:FF:FF:FF:FF`), and multicast packets if configured.
- Demultiplexes based on the 16-bit EtherType field:
  - `0x0806`: Dispatched to ARP Engine.
  - `0x0800`: Dispatched to IPv4 Engine.
  - Others: Dropped safely with `rx_dropped` counter incremented.

### 2.5 Address Resolution Protocol (ARP - RFC 826)
- **ARP Cache Table:** 64-entry LRU table mapping IPv4 addresses to 48-bit MAC addresses.
- **Entry Lifecycle:** Entries timeout after 300 seconds; stale entries transition through `RESOLVING`, `VALID`, `STALE`.
- **Query Queue:** When transmitting an IP packet without a known gateway/destination MAC, the packet is queued, an ARP Request is broadcast, and the queue flushes upon receiving an ARP Reply.

### 2.6 Internet Protocol Version 4 (IPv4 - RFC 791)
- **Header Validation:** Validates version (`4`), Internet Header Length ($\text{IHL} \ge 5$), total length, and 16-bit ones' complement header checksum.
- **Routing Engine:** Default gateway fallback routing:
  $$\text{Target Gateway} = ((\text{DestIP} \land \text{Netmask}) == (\text{LocalIP} \land \text{Netmask})) \ ? \ \text{DestIP} : \text{GatewayIP}$$
- **Fragmentation Policy:** Initial implementation sets Don't Fragment (`DF = 1`) and drops incoming fragmented packets exceeding MTU to defend against fragment reassembly exhaustion attacks.

### 2.7 Internet Control Message Protocol (ICMP - RFC 792)
- **Echo Request (Type 8):** When received, automatically constructs and transmits an **Echo Reply (Type 0)** preserving the identifier, sequence number, and data payload.
- **Echo Client:** Supports kernel-level and userspace ping utilities with millisecond round-trip time (RTT) tracking.

### 2.8 User Datagram Protocol (UDP - RFC 768)
- Connectionless, low-overhead transport.
- Validates UDP header (Source Port, Destination Port, Length, Checksum).
- Demultiplexes incoming datagrams to registered listening sockets based on destination port.

### 2.9 Transmission Control Protocol (TCP - RFC 793)
- Full RFC 793 state machine implementing 11 standard states:
  `CLOSED`, `LISTEN`, `SYN_SENT`, `SYN_RECEIVED`, `ESTABLISHED`, `FIN_WAIT_1`, `FIN_WAIT_2`, `CLOSE_WAIT`, `CLOSING`, `LAST_ACK`, `TIME_WAIT`.
- **Sliding Window:** Dynamic window size advertisement based on receive socket buffer capacity.
- **Sequence Tracking:** 32-bit sequence and acknowledgement number verification.
- **Retransmission:** Adaptive Retransmission Timeout (RTO) with exponential backoff.
- **SYN Flood Defense:** Initial SYN cookies to resist half-open connection exhaustion.

### 2.10 Dynamic Host Configuration Protocol (DHCP Client - RFC 2131)
- **State Machine:** `INIT` $\rightarrow$ `SELECTING` $\rightarrow$ `REQUESTING` $\rightarrow$ `BOUND` $\rightarrow$ `RENEWING`.
- Transmits `DHCPDISCOVER` on UDP port 67/68 with random transaction ID.
- Parses `DHCPOFFER`, extracts candidate IP, subnet mask, gateway, and DNS servers.
- Transmits `DHCPREQUEST`, receives `DHCPACK`, and automatically applies network configuration to `net_device_t`.

### 2.11 Domain Name System (DNS Resolver - RFC 1035)
- Standard recursive UDP query on port 53.
- Encodes domain names into label format (e.g. `3www6google3com0`).
- Parses DNS response `A` records (Type 1, Class 1) to resolve 32-bit IPv4 addresses.

### 2.12 Socket Abstraction & File Descriptor Integration
- Sockets represented as kernel objects (`net_socket_t`) integrated into the process file descriptor table (`proc_fd_t.vfs_fd`).
- Supported operations:
  - `socket(domain, type, protocol)`
  - `bind(sockfd, addr, addrlen)`
  - `connect(sockfd, addr, addrlen)`
  - `listen(sockfd, backlog)`
  - `accept(sockfd, addr, addrlen)`
  - `send(sockfd, buf, len, flags)`
  - `recv(sockfd, buf, len, flags)`
  - `close(sockfd)`

### 2.13 HTTP Client & TLS Integration
- **HTTP/1.1 Client:** Simple text-based protocol parser supporting `GET` and `POST` over standard TCP stream sockets (port 80).
- **TLS Strategy:** TLS 1.3 requires extensive cryptographic primitives (ECDHE, AES-GCM, SHA-256, X.509 certificate parsing). Plan integrates a lightweight, freestanding C library (such as an embedded port of mbedTLS or BearSSL) layered directly on top of the native TCP socket interface.

### 2.14 Network Configuration Service
- Coordinates runtime configuration (`sysconfig64` integration).
- Manages static IP assignments vs dynamic DHCP leases.
- Preserves network configuration parameters across userspace invocations.

---

## 3. Component Dependencies & Implementation Ordering

```
+-------------------------------------------------------------+
| Stage 1: Hardware Abstraction & Driver                      |
| [net_device_t] -> [pci64 detection] -> [e1000 driver]       |
+-------------------------------------------------------------+
                              |
+-------------------------------------------------------------+
| Stage 2: Link Layer & Core Buffers                          |
| [net_buf_t pool] -> [Ethernet framing] -> [ARP Cache]       |
+-------------------------------------------------------------+
                              |
+-------------------------------------------------------------+
| Stage 3: Internet & ICMP                                    |
| [IPv4 Engine] -> [ICMP Ping Responder]                      |
+-------------------------------------------------------------+
                              |
+-------------------------------------------------------------+
| Stage 4: Basic Transport & Auto-Config                      |
| [UDP Engine] -> [DHCP Client] -> [DNS Resolver]             |
+-------------------------------------------------------------+
                              |
+-------------------------------------------------------------+
| Stage 5: Advanced Transport & Sockets                       |
| [TCP Engine] -> [BSD Socket Layer] -> [Syscall Expansion]   |
+-------------------------------------------------------------+
                              |
+-------------------------------------------------------------+
| Stage 6: Userspace & Applications                           |
| [Terminal Net Utils] -> [Desktop Network Manager]           |
+-------------------------------------------------------------+
```
