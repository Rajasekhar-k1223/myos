# ELSEA OS — Sprint 6 Phase 3: Report 06
# RFC 792 ICMP Protocol Engine Architecture & Implementation

## 1. Executive Summary

This report documents the native x86-64 Internet Control Message Protocol (ICMP) engine implemented for ELSEA OS in Sprint 6 Phase 3. The ICMP engine handles network diagnostic messages, specifically RFC 792 Echo Request (Type 8, Code 0) generation and Echo Reply (Type 0, Code 0) generation and tracking.

---

## 2. ICMP Header Architecture

The ICMP header is defined in `src/arch/x86_64/net/icmp64.h`:

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t  type;     /* ICMP Message Type (8 = Echo Request, 0 = Echo Reply) */
    uint8_t  code;     /* ICMP Subtype Code (0 for Echo) */
    uint16_t checksum; /* 16-bit one's complement checksum over ICMP msg */
    uint16_t id;       /* Identifier (host byte order converted to big-endian) */
    uint16_t sequence; /* Sequence number (host byte order converted to big-endian) */
} icmp_header_t;
#pragma pack(pop)
```

The header is exactly 8 bytes long. When data is attached (such as in ping packets), payload bytes follow directly after `sequence`.

---

## 3. Message Processing Pipeline

### 3.1 Reception & Demultiplexing
When IPv4 datagrams with protocol `IPV4_PROTO_ICMP` (1) are received, `ipv4_receive()` calls `icmp64_receive(dev, src_ip, payload, len)`.

```
                    +-----------------------+
                    | Inbound ICMP Message  |
                    +-----------+-----------+
                                |
                                v
                    /-----------------------\
                   <  Length < 8 or Bad Csum?>
                    \-----------------------/
                           /          \
                     YES  /            \  NO
                         v              v
               +----------------+  /------------------------\
               | Drop & Record  | < Type == 8 (Echo Request)? >
               +----------------+  \------------------------/
                                          /          \
                                    YES  /            \  NO
                                        v              v
                             +------------------+  /----------------------\
                             | Generate Echo    | < Type == 0 (Echo Reply) >
                             | Reply to src_ip  |  \----------------------/
                             +------------------+         /          \
                                                    YES  /            \  NO
                                                        v              v
                                             +----------------+  +----------------+
                                             | Match Ping ID  |  | Drop as        |
                                             | & Wake Ping    |  | Unsupported    |
                                             +----------------+  +----------------+
```

### 3.2 Automated Echo Reply Generation
When an incoming Echo Request is validated:
1. `s_icmp_stats.echo_requests_recv` is incremented.
2. A response buffer is allocated on the kernel stack.
3. The request's entire payload and identifiers (`id`, `sequence`) are mirrored.
4. `reply_hdr->type` is set to `0` (`ICMP_TYPE_ECHO_REPLY`).
5. `reply_hdr->code` is set to `0` (`ICMP_CODE_ECHO`).
6. The checksum is recomputed over the entire buffer.
7. The datagram is sent back to `src_ip` using `ipv4_send()`.

### 3.3 Active Ping Tracking & Matching
When the kernel is awaiting an Echo Reply:
- `s_ping_waiting` is set to `true`.
- Expected `id` and `sequence` numbers are registered.
- When an Echo Reply matches both `id` and `sequence`, `s_ping_received` is set to `true`, waking the waiting ping loop.

### 3.4 Unsupported Message Handling
ICMP types other than Echo Request and Echo Reply (e.g. Timestamp Request Type 13, Information Request Type 15) are safely discarded without error, incrementing `unsupported_type_dropped`.
