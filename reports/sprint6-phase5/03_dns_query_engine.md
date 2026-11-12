# Sprint 6 Phase 5: DNS Query Construction Engine

## 1. RFC 1035 Header Specification

Every DNS message begins with a 12-byte header formatted according to RFC 1035:

```text
 0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                      ID                       |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|QR|   Opcode  |AA|TC|RD|RA|   Z    |   RCODE   |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                    QDCOUNT                    |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                    ANCOUNT                    |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                    NSCOUNT                    |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
|                    ARCOUNT                    |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
```

### In-Kernel C Structure (`dns64.h`)
```c
typedef struct __attribute__((packed)) {
    uint16_t id;          /* Transaction ID */
    uint16_t flags;       /* Query/Response flags */
    uint16_t qdcount;     /* Question count */
    uint16_t ancount;     /* Answer record count */
    uint16_t nscount;     /* Authority record count */
    uint16_t arcount;     /* Additional record count */
} dns_header_t;
```

## 2. Query Flag Configuration

For standard recursive queries:
- `QR = 0` (Query)
- `Opcode = 0` (Standard query)
- `TC = 0` (Not truncated)
- `RD = 1` (Recursion Desired)
- Flags value: `0x0100` (`DNS_FLAG_RD`)
- `QDCOUNT = 1`
- `ANCOUNT = 0`, `NSCOUNT = 0`, `ARCOUNT = 0`

## 3. QNAME Encoding Algorithm

The domain name is converted into length-prefixed labels terminated with a null byte (`0x00`).
For example, `example.com`:
- Label 1: length `7`, string `example` (`\x07example`)
- Label 2: length `3`, string `com` (`\x03com`)
- Terminator: length `0` (`\x00`)

Following the QNAME:
- `QTYPE`: `0x0001` (Type A, IPv4 host address)
- `QCLASS`: `0x0001` (Class IN, Internet)

## 4. Transmission and ARP Pre-Resolution

Prior to transmitting the UDP datagram over port 53, `dns_lookup_ex()` verifies the MAC address of the target DNS server via `arp64_resolve()`. If the entry is not yet cached, an ARP request is issued and resolved before datagram dispatch, preventing dropped packets during initial discovery.
