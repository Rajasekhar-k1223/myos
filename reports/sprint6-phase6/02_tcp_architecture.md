# ELSEA OS – Sprint 6 Phase 6: Report 02
# Native TCP Architecture & RFC 9293 Compliance

## 1. Architectural Overview

ELSEA OS implements a native RFC 9293 Transmission Control Protocol (TCP) engine in 64-bit Long Mode under x86-64 UEFI. The TCP engine is layered directly on top of the native IPv4 protocol layer (`ipv4_64.c`) and interacts with the physical network device via the unified network device interface (`net_device.h`).

```
+-----------------------------------------------------------------+
|                ELSEA OS Application / Diagnostic Layer          |
|                  (e.g., Live Gateway Echo Test, CLI)            |
+-----------------------------------------------------------------+
                                |
                                v
+-----------------------------------------------------------------+
|               ELSEA OS Transport Layer (RFC 9293)               |
|      tcp64_connect()  tcp64_listen()  tcp64_send()  tcp64_recv()|
|   +-----------------------------------------------------------+ |
|   |         Transmission Control Block Pool (16 TCBs)         | |
|   |  State Machine | Sliding Window | Retransmission Timers   | |
|   +-----------------------------------------------------------+ |
+-----------------------------------------------------------------+
                                |
                                v
+-----------------------------------------------------------------+
|               ELSEA OS Internet Layer (RFC 791 IPv4)            |
|       ipv4_receive() -> Demultiplex IPV4_PROTO_TCP (6)          |
|       ipv4_send()    <- Transmit encapsulated TCP segment       |
+-----------------------------------------------------------------+
                                |
                                v
+-----------------------------------------------------------------+
|             ELSEA OS Link Layer (Ethernet L2 / ARP)             |
|       ethernet64_send()  /  arp64_resolve()                     |
+-----------------------------------------------------------------+
                                |
                                v
+-----------------------------------------------------------------+
|             Intel 82540EM (e1000) Gigabit NIC Driver            |
|       Direct DMA Descriptors | MMIO Register Rings              |
+-----------------------------------------------------------------+
```

## 2. Header Structure & Encoding

The TCP header is defined in `src/arch/x86_64/net/tcp64.h` using packed layout conforming exactly to RFC 9293 §3.1:

```c
#pragma pack(push, 1)
typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq_num;
    uint32_t ack_num;
    uint8_t  data_offset_res;  /* High 4 bits: Data offset in 32-bit words, Low 4 bits: reserved */
    uint8_t  flags;            /* Control flags: URG, ACK, PSH, RST, SYN, FIN */
    uint16_t window_size;
    uint16_t checksum;
    uint16_t urgent_ptr;
} tcp_header_t;
#pragma pack(pop)
```

### Control Flags
- `TCP_FLAG_FIN` (`0x01`): Indicates sender has finished sending data.
- `TCP_FLAG_SYN` (`0x02`): Synchronizes sequence numbers during connection establishment.
- `TCP_FLAG_RST` (`0x04`): Resets the connection upon unrecoverable error or invalid segment.
- `TCP_FLAG_PSH` (`0x08`): Requests immediate receiver push to application buffer.
- `TCP_FLAG_ACK` (`0x10`): Validates acknowledgment field.
- `TCP_FLAG_URG` (`0x20`): Urgent pointer valid flag.

## 3. RFC 9293 Design Constraints & Invariants

1. **Zero Dynamic Allocation**: Fast-path segment processing allocates no kernel memory dynamically; all 16 TCB structures with their circular buffers reside in static BSS storage.
2. **Modulo $2^{32}$ Sequence Arithmetic**: All sequence calculations strictly use signed delta macros (`SEQ_LT`, `SEQ_LEQ`, `SEQ_GT`, `SEQ_GEQ`) to prevent sequence number wrapping vulnerabilities.
3. **Deterministic Reset Generation**: Inbound segments with no matching active or listening TCB trigger RFC 9293 §3.10.7 RST responses with correct sequence/acknowledgment pairing.
4. **Bounded Buffers**: Each TCB manages 4096-byte RX and TX circular ring buffers, preventing denial-of-service memory exhaustion.
